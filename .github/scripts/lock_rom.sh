#!/usr/bin/env bash
# lock_rom.sh <public key> <rom.zip> <new folder>: encrypts a ROM so that only the owner of the private key can open it.
# To open: openssl pkeyutl -decrypt -inkey <private key> -pkeyopt rsa_padding_mode:oaep -in key.enc -out pw
#          openssl enc -d -aes-256-ctr -pbkdf2 -in <rom>.zip.enc -out <rom>.zip -pass file:pw, then compare with sha256.txt
set -euo pipefail
PW="$(mktemp)"
trap 'rm -f "$PW"' EXIT
mkdir "$3"
openssl rand -hex 32 > "$PW"
openssl pkeyutl -encrypt -pubin -inkey "$1" -pkeyopt rsa_padding_mode:oaep -in "$PW" -out "$3/key.enc"
openssl enc -aes-256-ctr -pbkdf2 -in "$2" -out "$3/$(basename "$2").enc" -pass "file:$PW"
openssl dgst -sha256 -r "$2" | cut -d ' ' -f 1 > "$3/sha256.txt"
