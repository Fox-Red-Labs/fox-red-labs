#!/bin/bash
# SPDX-License-Identifier: BSD-3-Clause
# Throwaway test CA and two server certificates into <dir> (never commit them):
#  good: signed by ca.pem, name nbserver.local; bad: signed by other-ca.pem (the board does not trust it).
set -eu
D="${1:?folder}"; mkdir -p "$D"; cd "$D"
for ca in ca other-ca; do
  [ -f $ca.pem ] || openssl req -x509 -newkey ec -pkeyopt ec_paramgen_curve:prime256v1 -nodes -keyout $ca.key -out $ca.pem \
    -subj "/CN=Net blocks test $ca" -days 3650 -addext "basicConstraints=critical,CA:TRUE" -addext "keyUsage=critical,keyCertSign" 2>/dev/null
done
for n in good bad; do
  [ -f $n.pem ] || { signer=ca; [ $n = bad ] && signer=other-ca
    openssl req -newkey ec -pkeyopt ec_paramgen_curve:prime256v1 -nodes -keyout $n.key -out $n.csr -subj "/CN=nbserver.local" 2>/dev/null
    printf "subjectAltName=DNS:nbserver.local\nbasicConstraints=CA:FALSE\n" > $n.ext
    openssl x509 -req -in $n.csr -CA $signer.pem -CAkey $signer.key -CAcreateserial -out $n.pem -days 3650 -extfile $n.ext 2>/dev/null; }
done
echo "$D"
