#!/bin/sh

cd "$(dirname "$0")"

rm -f -r pkgroot
mkdir pkgroot

dq-pkg instdeps root=pkgroot
