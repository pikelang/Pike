# TLS tools

Standalone applications for testing the SSL and Standards modules by
hand. They are kept here, and not in `lib/modules`, so that they don't
become part of the modules: files there are installed, can be indexed as
e.g. `SSL.<name>`, and are precompiled with the module. If one file can't be
precompiled, the installer discards the precompiled files of the whole
module.

They are not run by `make verify`. Run them from the top of the source
tree with the built Pike, e.g. `bin/pike tools/tls/https.pike`.

## openssl_interop.pike

Tests the interoperability with OpenSSL. Makes a request in both
directions for every cipher suite, key exchange group and signature
algorithm that both sides support, and tests client certificates.

    bin/pike tools/tls/openssl_interop.pike --openssl=/path/to/openssl

`--help` lists the options. OpenSSL 3.5 or later is needed for the
post-quantum groups. Exits with 0 if all tests passed.

## asn1_interop.pike

Tests the interoperability of `Standards.ASN1`, `Standards.PKCS` and
`Standards.X509` with OpenSSL: ASN.1 encodings, keys, signatures,
certificate requests and certificates, written by one side and read by
the other.

    bin/pike tools/tls/asn1_interop.pike --openssl=/path/to/openssl

OpenSSL 3.0 or later is needed. Exits with 0 if all tests passed.

## https.pike

A minimal HTTPS server that uses generated, self-signed certificates and
allows old protocol versions and cipher suites. Only for testing. It is
configured with defines:

    bin/pike -DPORT=4433 tools/tls/https.pike
    bin/pike -DPORT=4433 -DHTTPS_CLIENT tools/tls/https.pike

The second command runs it as a client, which connects to `HOST`
(default `"127.0.0.1"`). The default port is 25678. `CIPHER_BITS`,
`RSA_BITS`, `DSA_BITS` and `KE_MODE` can also be set, and `SSL3_DEBUG`
gives more output.

## letsencrypt_server.pike

An HTTPS server on port 443 that uses a real certificate, e.g. from
Let's Encrypt. It reads `fullchain.pem` and `privkey.pem` from the
directory of the script. Never commit those files.
