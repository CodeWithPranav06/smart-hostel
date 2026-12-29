#!/bin/sh
# Builds and starts Smart Hostel on Linux or macOS. Needs gcc or clang.
cd "$(dirname "$0")" && cc -std=gnu99 -O2 server.c -o smarthostel && ./smarthostel --open
