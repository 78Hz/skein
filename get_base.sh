#!/bin/sh
# Fetch fm1-base at the commit Gardenia, Masque and Kist are built on.
set -e
cd "$(dirname "$0")"
[ -d fm1-base/tools ] || git clone -q https://github.com/charlesvestal/fm1-base fm1-base
git -C fm1-base checkout -q b7b25a495cc9b0408d4d9d96934d8f571c7b1728
git -C fm1-base submodule update --init --recursive -q
