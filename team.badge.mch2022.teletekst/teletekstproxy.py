from flask import Flask, request
import requests


app = Flask(__name__)

@app.route("/<page>")
def hello_world(page):
    if page.isnumeric():
        return requests.get(f'https://teletekst-data.nos.nl/json/{page}-1').text

app.run(host="0.0.0.0", port=80)