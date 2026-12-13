#!/bin/sh

cd "$(dirname "$0")"

#rm -f -r pkgroot
#mkdir pkgroot

../../build/dq-pkg instdeps root=pkgroot
