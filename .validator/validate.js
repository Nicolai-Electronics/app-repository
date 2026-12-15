const fs = require("fs");
const path = require("path");
const Ajv = require("ajv");
const ajv = new Ajv();

const schema = JSON.parse(fs.readFileSync("schema.json"));
const spdxLicenseIds = new Set(
  fs
    .readFileSync(path.join(__dirname, "spdx.txt"), "utf8")
    .split(/\r?\n/)
    .filter(Boolean),
);
const metadataPath = process.argv[2];
const data = JSON.parse(fs.readFileSync(metadataPath));
const valid = ajv.validate(schema, data);

if (!valid) {
  console.log(ajv.errors);
  process.exit(1)
}

function isLicenseRef(identifier) {
  return /^LicenseRef-.+$/.test(identifier);
}

function isLicenseIdentifier(identifier) {
  return spdxLicenseIds.has(identifier) || isLicenseRef(identifier);
}

function tokenizeLicenseExpression(expression) {
  const tokens = [];
  let position = 0;

  while (position < expression.length) {
    if (/\s/.test(expression[position])) {
      position += 1;
    } else if (expression[position] === "(" || expression[position] === ")" || expression[position] === "+") {
      tokens.push(expression[position]);
      position += 1;
    } else {
      const start = position;
      while (
        position < expression.length &&
        !/\s/.test(expression[position]) &&
        !["(", ")", "+"].includes(expression[position])
      ) {
        position += 1;
      }
      tokens.push(expression.slice(start, position));
    }
  }

  return tokens;
}

function isValidLicenseExpression(expression) {
  const tokens = tokenizeLicenseExpression(expression);
  let position = 0;

  function peek() {
    return tokens[position];
  }

  function consume(expected) {
    if (peek() !== expected) {
      return false;
    }
    position += 1;
    return true;
  }

  function parsePrimary() {
    if (consume("(")) {
      if (!parseOr() || !consume(")")) {
        return false;
      }
    } else if (!isLicenseIdentifier(peek())) {
      return false;
    } else {
      position += 1;
      consume("+");
    }

    return true;
  }

  function parseWith() {
    if (!parsePrimary()) {
      return false;
    }

    if (consume("WITH")) {
      if (
        ["AND", "OR", "WITH"].includes(peek()) ||
        !/^[A-Za-z0-9][A-Za-z0-9.-]*$/.test(peek() || "")
      ) {
        return false;
      }
      position += 1;
    }
    return true;
  }

  function parseAnd() {
    if (!parseWith()) {
      return false;
    }
    while (consume("AND")) {
      if (!parseWith()) {
        return false;
      }
    }
    return true;
  }

  function parseOr() {
    if (!parseAnd()) {
      return false;
    }
    while (consume("OR")) {
      if (!parseAnd()) {
        return false;
      }
    }
    return true;
  }

  return tokens.length > 0 && parseOr() && position === tokens.length;
}

if (!isValidLicenseExpression(data.license_type)) {
  console.log(`Invalid SPDX license expression: ${data.license_type}`);
  process.exit(1);
}

if (
  tokenizeLicenseExpression(data.license_type).some(isLicenseRef) &&
  (!Object.prototype.hasOwnProperty.call(data, "license_file") ||
    typeof data.license_file !== "string" ||
    data.license_file.length === 0)
) {
  console.log("license_file is required when license_type contains LicenseRef-");
  process.exit(1);
}

const appDir = path.dirname(metadataPath);
const missingAssets = [];

if (
  Object.prototype.hasOwnProperty.call(data, "license_file") &&
  (!fs.existsSync(path.join(appDir, data.license_file)) ||
    !fs.statSync(path.join(appDir, data.license_file)).isFile())
) {
  console.log(`License file does not exist: ${data.license_file}`);
  process.exit(1);
}

data.application.forEach((application, applicationIndex) => {
  (application.assets || []).forEach((asset) => {
    const assetPath = path.join(appDir, asset.source_file);
    if (!fs.existsSync(assetPath)) {
      missingAssets.push({
        application: applicationIndex,
        targets: application.targets,
        source_file: asset.source_file,
      });
    }
  });
});

if (missingAssets.length > 0) {
  console.log("Missing asset files:", missingAssets);
  process.exit(1)
}

process.exit(0)
