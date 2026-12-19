# SPDX-License-Identifier: MIT
# Purpose: top-level CMake entry for the Tanmatsu serial terminal app.
# Relation: pulls in ESP-IDF's project build; component details live in main/.
cmake_minimum_required(VERSION 3.16)

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(application)
