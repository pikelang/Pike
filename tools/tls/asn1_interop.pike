#pike __REAL_VERSION__
#charset utf-8
#require constant(Crypto.RSA)

//! Interoperability test of @[Standards.ASN1], @[Standards.PKCS] and
//! @[Standards.X509] with OpenSSL.
//!
//! Each test is made in both directions: Pike writes something that
//! the @tt{openssl@} command line tool reads or checks, and OpenSSL
//! writes something that Pike reads or checks.
//!
//! @dl
//!   @item asn1
//!     DER encodings of the ASN.1 types, compared with OpenSSL's
//!     (@tt{openssl asn1parse -genstr@}), and decoded.
//!   @item pkcs
//!     Public keys (SubjectPublicKeyInfo), private keys (PKCS #8 and
//!     the traditional formats), signatures and certificate requests,
//!     for each key type.
//!   @item x509
//!     Self-signed certificates for each key type and hash, CA-signed
//!     certificates, and certificate extensions.
//! @enddl
//!
//! @code
//!   pike tools/tls/asn1_interop.pike [options]
//! @endcode
//!
//! Options:
//! @dl
//!   @item --openssl=PATH
//!     The @tt{openssl@} binary. Defaults to @tt{openssl@} in
//!     @tt{PATH@}. OpenSSL 3.0 or later is needed.
//!   @item --sections=asn1,pkcs,x509
//!     The kinds of tests to run. Defaults to all of them.
//!   @item --filter=TEXT
//!     Only run the tests whose name contains @tt{TEXT@}.
//!   @item --verbose, -v
//!     Show the OpenSSL commands and output for failed tests.
//!   @item --keep
//!     Keep the directory with the files that were exchanged.
//! @enddl
//!
//! Exits with 0 if all tests passed, and 1 otherwise. A direction
//! that one side doesn't support is shown as @tt{n/a@}, and isn't a
//! failure.

// NB: Before the import, which has a String class.
constant string_trim = String.trim;
constant string2hex_ = String.string2hex;

import Standards.ASN1.Types;

constant MESSAGE = "The quick brown fox jumps over the lazy dog.\n";

string openssl = "openssl";
int verbose;
string dir;

//! The OpenSSL commands of the current test direction, and their
//! output.
array(string) log = ({});

//! A test, with a function for each direction. They return 0 if the
//! test passed, a string with the reason if it failed, or a string
//! starting with @expr{"n/a: "@} if that direction can't be tested.
class Test(string section, string name,
           function(:string|zero) pike_writes,
           function(:string|zero) pike_reads)
{
}

// Helpers

//! Runs @tt{openssl@}. Returns its exit code and output (stdout and
//! stderr).
array(int|string) run_openssl(array(string) args, string|void input)
{
  log += ({ "openssl " + args * " " });
  mapping(string:string|int) res;
  if (mixed err = catch {
      res = Process.run(({ openssl }) + args,
                        ([ "stdin": input || "" ]));
    }) {
    return ({ -1, describe_error(err) });
  }
  string output = [string]res->stdout + [string]res->stderr;
  log += map(string_trim(output) / "\n", lambda(string l) {
      return "| " + l;
    });
  return ({ [int]res->exitcode, output });
}

//! Runs @tt{openssl@}, and returns 0 if it succeeded, or a reason.
string|zero openssl_ok(array(string) args, string|void expect)
{
  [int code, string output] = run_openssl(args);
  if (code) return "OpenSSL failed: " + first_error(output);
  if (expect && !has_value(output, expect))
    return "OpenSSL: " + first_error(output);
  return 0;
}

string first_error(string output)
{
  foreach(output / "\n", string line) {
    if (has_value(line, ":error:")) {
      array(string) parts = line / ":";
      return sizeof(parts) > 5 ? parts[5] : line;
    }
  }
  return string_trim((output / "\n")[0]);
}

string file(string name)
{
  return combine_path(dir, name);
}

string save(string name, string data)
{
  Stdio.write_file(file(name), data);
  return file(name);
}

string load(string name)
{
  return Stdio.read_file(file(name)) || "";
}

string(7bit) hex(string s)
{
  return string2hex_(s);
}

// ASN.1

// NB: A lambda made in a foreach shares the loop variable (and the
//     locals of the loop body) with those made in the other
//     iterations. The tests are therefore made with map() or
//     functions, which give each its own.

//! An ASN.1 value: OpenSSL's @tt{-genstr@} (or @tt{-genconf@}, if it
//! has a newline) for it, the Pike object, and a check of the decoded
//! value.
class ASN1Value(string name, string openssl_spec,
                function(:Object) make,
                function(Object:int)|void check)
{
}

array(ASN1Value) asn1_values()
{
  array(ASN1Value) res = ({});
  res += map(({ 0, 1, -1, 127, 128, -128, -129, 255, 256, 65535, -65536,
                 1 << 64, -(1 << 64), (1 << 200) + 12345 }), lambda(int i) {
      return ASN1Value(sprintf("INTEGER %s", (string)i)[..40], "INTEGER:" + i,
                       lambda() { return Integer(i); },
                       lambda(Object o) { return o->value == i; });
    });
  res += ({
    ASN1Value("ENUMERATED 5", "ENUMERATED:5",
              lambda() { return Enumerated(5); },
              lambda(Object o) { return o->value == 5; }),
    ASN1Value("BOOLEAN TRUE", "BOOLEAN:TRUE",
              lambda() { return Boolean(1); },
              lambda(Object o) { return o->value == 1; }),
    ASN1Value("BOOLEAN FALSE", "BOOLEAN:FALSE",
              lambda() { return Boolean(0); },
              lambda(Object o) { return o->value == 0; }),
    ASN1Value("NULL", "NULL:", lambda() { return Null(); }),
  });
  res += map(({ ({ 1, 2, 840, 113549, 1, 1, 11 }), ({ 2, 5, 29, 17 }),
                 ({ 1, 3, 6, 1, 4, 1, 311, 21, 20 }), ({ 2, 999, 1234567 }),
                 ({ 1, 3, 101, 112 }), ({ 0, 9, 2342, 19200300, 100, 1, 1 }) }),
             lambda(array(int) id) {
      return ASN1Value("OBJECT IDENTIFIER " + (array(string))id * ".",
                       "OID:" + (array(string))id * ".",
                       lambda() { return Identifier(@id); },
                       lambda(Object o) { return equal(o->id, id); });
    });
  // NB: A command line argument can't be longer than 128 KiB, so the
  //     largest one is 60000 bytes, in hex.
  res += map(({ "", "\0\1\2\377", "x" * 200, "y" * 60000 }), lambda(string s) {
      return ASN1Value(sprintf("OCTET STRING %d bytes", sizeof(s)),
                       sizeof(s) ? "FORMAT:HEX,OCTETSTRING:" + hex(s) :
                       "OCTETSTRING:",
                       lambda() { return OctetString(s); },
                       lambda(Object o) { return o->value == s; });
    });
  res += ({
    ASN1Value("BIT STRING bytes", "FORMAT:HEX,BITSTRING:00ff10",
              lambda() { return BitString("\0\377\20"); },
              lambda(Object o) { return o->value == "\0\377\20"; }),
    ASN1Value("BIT STRING named bits 0,3,9", "FORMAT:BITLIST,BITSTRING:0,3,9",
              lambda() { return BitString()->set_from_ascii("1001000001"); },
              lambda(Object o) {
                return (o->value == "\220@") && (o->unused == 6);
              }),
  });
  res += map(({ ({ "UTF8String", "UTF8String", UTF8String,
                    "ascii, räksmörgås, \x263a, \x1f600" }),
                 ({ "PrintableString", "PRINTABLESTRING", PrintableString,
                    "Hello World (1+2=3)?" }),
                 ({ "IA5String", "IA5STRING", IA5String, "user@example.com" }),
                 ({ "VisibleString", "VISIBLESTRING", VisibleString,
                    "Visible~" }),
                 ({ "BMPString", "BMPSTRING", BMPString, "räksmörgås \x263a" }),
                 ({ "UniversalString", "UNIVERSALSTRING", UniversalString,
                    "räksmörgås \x1f600" }) }), lambda(array a) {
      [string name, string type, program p, string s] = a;
      return ASN1Value(name, "FORMAT:UTF8," + type + ":" + string_to_utf8(s),
                       lambda() { return p(s); },
                       lambda(Object o) { return o->value == s; });
    });
  res += ({
    ASN1Value("UTCTime", "UTCTIME:251231235959Z",
              lambda() { return UTC("251231235959Z"); },
              lambda(Object o) { return o->get_posix() == 1767225599; }),
    ASN1Value("GeneralizedTime", "GENERALIZEDTIME:20501231235959Z",
              lambda() { return GeneralizedTime("20501231235959Z"); },
              lambda(Object o) { return o->get_posix() == 2556143999; }),
    ASN1Value("SEQUENCE",
              "asn1=SEQUENCE:seq\n[seq]\na=INTEGER:1\nb=NULL\n"
              "c=OID:2.5.4.3\nd=UTF8String:abc\n",
              lambda() {
                return Sequence(({ Integer(1), Null(), Identifier(2, 5, 4, 3),
                                   UTF8String("abc") }));
              },
              lambda(Object o) { return sizeof(o->elements) == 4; }),
    ASN1Value("SEQUENCE empty", "asn1=SEQUENCE:seq\n[seq]\n",
              lambda() { return Sequence(({})); },
              lambda(Object o) { return !sizeof(o->elements); }),
    // X.690 11.6: DER sorts the elements of a SET OF by their
    // encodings.
    ASN1Value("SET OF, sorted",
              "asn1=SET:set\n[set]\na=INTEGER:2\nb=INTEGER:1\n"
              "c=INTEGER:256\n",
              lambda() { return Set(({ Integer(2), Integer(1), Integer(256) })); },
              lambda(Object o) { return sizeof(o->elements) == 3; }),
    ASN1Value("EXPLICIT [0]", "EXPLICIT:0,INTEGER:7",
              lambda() { return TaggedType0(Integer(7)); }),
    ASN1Value("EXPLICIT [3] SEQUENCE",
              "asn1=EXPLICIT:3,SEQUENCE:seq\n[seq]\na=BOOLEAN:TRUE\n",
              lambda() { return TaggedType3(Sequence(({ Boolean(1) }))); }),
    ASN1Value("IMPLICIT [1] INTEGER", "IMPLICIT:1,INTEGER:5",
              lambda() {
                Object o = Integer(5);
                o->cls = 2;
                o->tag = 1;
                return o;
              }),
    ASN1Value("IMPLICIT [2] IA5String", "IMPLICIT:2,IA5STRING:example.com",
              lambda() {
                Object o = IA5String("example.com");
                o->cls = 2;
                o->tag = 2;
                return o;
              }),
  });
  return res;
}

//! OpenSSL's DER encoding of @[v].
string|zero openssl_der(ASN1Value v)
{
  array(string) args = ({ "asn1parse", "-noout", "-out", file("openssl.der") });
  if (has_value(v->openssl_spec, "\n")) {
    args += ({ "-genconf", save("asn1.cnf", v->openssl_spec) });
  } else {
    args += ({ "-genstr", v->openssl_spec });
  }
  rm(file("openssl.der"));
  [int code, string output] = run_openssl(args);
  if (code) return 0;
  return load("openssl.der");
}

array(Test) asn1_tests()
{
  return map(asn1_values(), lambda(ASN1Value v) {
      return Test("ASN.1", v->name,
        lambda() {
          string der = v->make()->get_der();
          if (string err = openssl_ok(({ "asn1parse", "-inform", "DER",
                                         "-in", save("pike.der", der) })))
            return err;
          string expected = openssl_der(v);
          if (!expected) return "OpenSSL can't make it";
          if (der != expected)
            return sprintf("Pike %s, OpenSSL %s", hex(der)[..59],
                           hex(expected)[..59]);
          return 0;
        },
        lambda() {
          string der = openssl_der(v);
          if (!der) return "OpenSSL can't make it";
          Object o = Standards.ASN1.Decode.simple_der_decode(der);
          if (!o) return "Pike can't decode it";
          if (v->check && !v->check(o)) return sprintf("Decoded %O", o);
          if (o->get_der() != der)
            return sprintf("Encodes back as %s", hex(o->get_der())[..59]);
          return 0;
        });
    });
}

// Keys

//! The key types: Pike's key generator, and OpenSSL's options for
//! @tt{genpkey@}.
mapping(string:array) key_types()
{
  mapping(string:array) res = ([
    "RSA": ({ lambda() { return Crypto.RSA()->generate_key(2048); },
              ({ "-algorithm", "RSA", "-pkeyopt", "rsa_keygen_bits:2048" }) }),
    "DSA": ({ lambda() { return Crypto.DSA()->generate_key(2048, 256); },
              0 }),
  ]);
#if constant(Crypto.ECC.Curve)
  res["ECDSA P-256"] =
    ({ lambda() { return Crypto.ECC.SECP_256R1.ECDSA()->generate_key(); },
       ({ "-algorithm", "EC", "-pkeyopt", "ec_paramgen_curve:P-256" }) });
  res["ECDSA P-384"] =
    ({ lambda() { return Crypto.ECC.SECP_384R1.ECDSA()->generate_key(); },
       ({ "-algorithm", "EC", "-pkeyopt", "ec_paramgen_curve:P-384" }) });
  res["ECDSA P-521"] =
    ({ lambda() { return Crypto.ECC.SECP_521R1.ECDSA()->generate_key(); },
       ({ "-algorithm", "EC", "-pkeyopt", "ec_paramgen_curve:P-521" }) });
#endif
#if constant(Crypto.ECC.Curve25519)
  res["Ed25519"] = ({ lambda() {
                        return Crypto.ECC.Curve25519.EdDSA()->generate_key();
                      }, ({ "-algorithm", "ED25519" }) });
#endif
#if constant(Crypto.ECC.Curve448)
  res["Ed448"] = ({ lambda() {
                      return Crypto.ECC.Curve448.EdDSA()->generate_key();
                    }, ({ "-algorithm", "ED448" }) });
#endif
  return res;
}

//! The keys of each type, made by Pike and by OpenSSL. OpenSSL's are
//! in @tt{openssl-TYPE.pem@}, with the public key in
//! @tt{openssl-TYPE.pub.der@}.
mapping(string:Crypto.Sign.State) pike_keys = ([]);
mapping(string:string) openssl_pub = ([]);

string key_file(string type)
{
  return replace(type, " ", "-");
}

void make_keys()
{
  foreach(key_types(); string type; array info) {
    pike_keys[type] = info[0]();
    string name = key_file(type);
    array(string) options = info[1];
    if (!options) {
      // DSA: parameters first.
      run_openssl(({ "genpkey", "-genparam", "-algorithm", "DSA",
                     "-pkeyopt", "dsa_paramgen_bits:2048",
                     "-pkeyopt", "dsa_paramgen_q_bits:256",
                     "-out", file("dsa.param") }));
      options = ({ "-paramfile", file("dsa.param") });
    }
    run_openssl(({ "genpkey" }) + options +
                ({ "-out", file("openssl-" + name + ".pem") }));
    run_openssl(({ "pkey", "-in", file("openssl-" + name + ".pem"),
                   "-pubout", "-outform", "DER",
                   "-out", file("openssl-" + name + ".pub.der") }));
    openssl_pub[type] = load("openssl-" + name + ".pub.der");
  }
}

//! The public key of a Pike key, as OpenSSL reads it from @[der] in
//! @[format], or a reason it can't.
string|array(string) openssl_public_key(string der, string|void kind)
{
  array(string) args = ({ "pkey", "-inform", "DER",
                          "-in", save("pike-key.der", der),
                          "-pubout", "-outform", "DER",
                          "-out", file("pike-key.pub.der") });
  if (kind == "public") args += ({ "-pubin" });
  rm(file("pike-key.pub.der"));
  [int code, string output] = run_openssl(args);
  if (code) return ({ "OpenSSL can't read it: " + first_error(output) });
  return load("pike-key.pub.der");
}

string|zero compare_public_key(string|array(string) openssl,
                               Crypto.Sign.State key)
{
  if (arrayp(openssl)) return openssl[0];
  if (openssl != key->pkcs_public_key()->get_der())
    return "Different public key";
  return 0;
}

//! Pike's DER encodings of the private key of @[key], in PKCS #8
//! and the traditional format, if Pike has them.
mapping(string:function(Crypto.Sign.State:string)) pike_private_key_writers =
([
  "RSA PKCS #8": lambda(Crypto.Sign.State k) {
    return Standards.PKCS.RSA.build_private_key(k)->get_der();
  },
  "RSA PKCS #1": Standards.PKCS.RSA.private_key,
  "DSA PKCS #8": lambda(Crypto.Sign.State k) {
    return Standards.PKCS.DSA.build_private_key(k)->get_der();
  },
  "DSA traditional": Standards.PKCS.DSA.private_key,
#if constant(Crypto.ECC.Curve)
  "ECDSA PKCS #8": lambda(Crypto.Sign.State k) {
    return Standards.PKCS.ECDSA.build_private_key(k)->get_der();
  },
  "ECDSA SEC 1": Standards.PKCS.ECDSA.private_key,
#endif
#if constant(Crypto.ECC.Curve25519)
  "Ed25519 PKCS #8": lambda(Crypto.Sign.State k) {
    return Standards.PKCS.EdDSA.build_private_key(k)->get_der();
  },
  "Ed448 PKCS #8": lambda(Crypto.Sign.State k) {
    return Standards.PKCS.EdDSA.build_private_key(k)->get_der();
  },
#endif
]);

//! The hashes to test each key type with. 0 is the key's own, for
//! EdDSA.
mapping(string:array(string)) key_hashes = ([
  "RSA": ({ "SHA1", "SHA224", "SHA256", "SHA384", "SHA512" }),
  "RSA-PSS": ({ "SHA256", "SHA384", "SHA512" }),
  "DSA": ({ "SHA1", "SHA224", "SHA256" }),
  "ECDSA P-256": ({ "SHA1", "SHA256", "SHA384", "SHA512" }),
  "ECDSA P-384": ({ "SHA384" }),
  "ECDSA P-521": ({ "SHA512" }),
  "Ed25519": ({ 0 }),
  "Ed448": ({ 0 }),
]);

int(0..1) is_eddsa(string type)
{
  return has_prefix(type, "Ed");
}

//! The key, and the key type for @[key_types()], of a signature type.
string base_type(string type)
{
  return (type == "RSA-PSS") ? "RSA" : type;
}

Crypto.Sign.State signer(string type, Crypto.Sign.State key)
{
  return (type == "RSA-PSS") ? ([object]key)->PSS : key;
}

//! OpenSSL's options for a signature with @[hash] for @[type].
array(string) openssl_sign_options(string type, string|zero hash)
{
  array(string) res = hash ? ({ "-" + lower_case(hash) }) : ({});
  if (type == "RSA-PSS") {
    res += ({ "-sigopt", "rsa_padding_mode:pss",
              "-sigopt", "rsa_pss_saltlen:digest" });
  }
  return res;
}

Crypto.Hash pike_hash(string|zero hash)
{
  return hash ? [object(Crypto.Hash)]Crypto[hash] : Crypto.SHA512;
}

array(Test) pkcs_tests()
{
  array(Test) res = ({});
  foreach(sort(indices(pike_keys)), string key_type) res += lambda(string type) {
    array(Test) res = ({});
    Crypto.Sign.State key = pike_keys[type];
    string name = key_file(type);

    res += ({ Test("PKCS", type + " public key (SubjectPublicKeyInfo)",
      lambda() {
        return compare_public_key(
          openssl_public_key(key->pkcs_public_key()->get_der(), "public"),
          key);
      },
      lambda() {
        string der = openssl_pub[type];
        Crypto.Sign.State k = Standards.PKCS.parse_public_key(der);
        if (!k) return "Pike can't read it";
        if (k->pkcs_public_key()->get_der() != der)
          return "Encodes back differently";
        return 0;
      }) });

    // PKCS #8, and the traditional format.
    foreach(({ "PKCS #8", "traditional" }), string key_format)
      res += lambda(string format) {
      string writer_name = (format == "PKCS #8") ?
        (has_prefix(type, "ECDSA") ? "ECDSA PKCS #8" :
         (type / " ")[0] + " PKCS #8") :
        ([ "RSA": "RSA PKCS #1", "DSA": "DSA traditional" ])[type] ||
        (has_prefix(type, "ECDSA") ? "ECDSA SEC 1" : 0);
      return ({ Test("PKCS", type + " private key, " + format,
        lambda() {
          function(Crypto.Sign.State:string) writer =
            writer_name && pike_private_key_writers[writer_name];
          if (!writer) {
            if (!writer_name) return "n/a: No such format";
            return "n/a: Pike can't write it";
          }
          return compare_public_key(openssl_public_key(writer(key)), key);
        },
        lambda() {
          if (!writer_name) return "n/a: No such format";
          // NB: pkey -outform DER writes the traditional format for
          //     RSA, also without -traditional.
          array(string) args = (format == "PKCS #8") ?
            ({ "pkcs8", "-topk8", "-nocrypt" }) :
            ({ "pkey", "-traditional" });
          args += ({ "-in", file("openssl-" + name + ".pem"),
                     "-outform", "DER", "-out", file("openssl-key.der") });
          rm(file("openssl-key.der"));
          [int code, string output] = run_openssl(args);
          if (code) return "OpenSSL failed: " + first_error(output);
          string der = load("openssl-key.der");
          Crypto.Sign.State k;
          mixed err = catch {
              k = (format == "PKCS #8") ?
                Standards.PKCS.parse_private_key(der) :
                Standards.X509.parse_private_key(der);
            };
          if (err) return "Pike error: " + (describe_error(err) / "\n")[0];
          if (!k) return "Pike can't read it";
          if (k->pkcs_public_key()->get_der() != openssl_pub[type])
            return "Different public key";
          return 0;
        }) });
    }(key_format);
    return res;
  }(key_type);

  // Signatures.
  foreach(sort(indices(key_hashes)), string sig_type) {
    if (!pike_keys[base_type(sig_type)]) continue;
    foreach(key_hashes[sig_type], string|zero sig_hash)
      res += lambda(string type, string|zero hash) {
      Crypto.Sign.State key = signer(type, pike_keys[base_type(type)]);
      string name = key_file(base_type(type));
      return ({ Test("PKCS", sprintf("%s signature%s", type,
                                     hash ? " with " + hash : ""),
        lambda() {
          // RSA-PSS: With a salt as long as the digest, as in TLS.
          // NB: mixed, since Crypto.Sign.State's pkcs_sign() has no salt
          //     length.
          mixed pss = key;
          string sig = (type == "RSA-PSS") ?
            pss->pkcs_sign(MESSAGE, pike_hash(hash),
                           pike_hash(hash)->digest_size()) :
            key->pkcs_sign(MESSAGE, pike_hash(hash));
          save("message", MESSAGE);
          save("pike.sig", sig);
          save("pike-pub.der", key->pkcs_public_key()->get_der());
          run_openssl(({ "pkey", "-pubin", "-inform", "DER",
                         "-in", file("pike-pub.der"),
                         "-out", file("pike-pub.pem") }));
          if (is_eddsa(type)) {
            return openssl_ok(({ "pkeyutl", "-verify", "-pubin",
                                 "-inkey", file("pike-pub.pem"), "-rawin",
                                 "-in", file("message"),
                                 "-sigfile", file("pike.sig") }),
                              "Signature Verified Successfully");
          }
          return openssl_ok(({ "dgst" }) +
                            openssl_sign_options(type, hash) +
                            ({ "-verify", file("pike-pub.pem"),
                               "-signature", file("pike.sig"),
                               file("message") }), "Verified OK");
        },
        lambda() {
          save("message", MESSAGE);
          rm(file("openssl.sig"));
          array(string) args = is_eddsa(type) ?
            ({ "pkeyutl", "-sign", "-inkey", file("openssl-" + name + ".pem"),
               "-rawin", "-in", file("message"),
               "-out", file("openssl.sig") }) :
            ({ "dgst" }) + openssl_sign_options(type, hash) +
            ({ "-sign", file("openssl-" + name + ".pem"),
               "-out", file("openssl.sig"), file("message") });
          [int code, string output] = run_openssl(args);
          if (code) return "OpenSSL failed: " + first_error(output);
          Crypto.Sign.State pub =
            Standards.PKCS.parse_public_key(openssl_pub[base_type(type)]);
          if (!pub) return "Pike can't read the public key";
          pub = signer(type, pub);
          mixed pss = pub;
          int(0..1) ok = (type == "RSA-PSS") ?
            pss->pkcs_verify(MESSAGE, pike_hash(hash), load("openssl.sig"),
                             pike_hash(hash)->digest_size()) :
            pub->pkcs_verify(MESSAGE, pike_hash(hash), load("openssl.sig"));
          if (!ok) return "Pike can't verify it";
          return 0;
        }) });
    }(sig_type, sig_hash);
  }

  // Certificate requests.
  foreach(sort(indices(pike_keys)), string key_type) res += lambda(string type) {
    Crypto.Sign.State key = pike_keys[type];
    return ({ Test("PKCS", type + " certificate request",
      lambda() {
        string der = Standards.PKCS.CSR.build_csr(
          key, Standards.PKCS.Certificate.build_distinguished_name(
                 ([ "commonName": "Pike interop" ])), ([]))->get_der();
        return openssl_ok(({ "req", "-inform", "DER",
                             "-in", save("pike.csr", der),
                             "-verify", "-noout", "-subject" }),
                          "verify OK") ||
          openssl_ok(({ "req", "-inform", "DER", "-in", file("pike.csr"),
                        "-noout", "-subject" }), "CN=Pike interop");
      },
      lambda() {
        return "n/a: Pike can't parse certificate requests";
      }) });
  }(key_type);
  return res;
}

// X.509

//! A @[Standards.X509.verify_certificate_chain()] of @[chain], from
//! leaf to root, with @[root] as the trusted authority.
string|zero pike_verify(array(string) chain, string root)
{
  Standards.X509.TBSCertificate ca = Standards.X509.decode_certificate(root);
  if (!ca) return "Pike can't decode the root";
  mapping m = Standards.X509.verify_certificate_chain(
    chain, ([ ca->subject->get_der(): ca->public_key ]), 1);
  if (!m->verified)
    return sprintf("Pike doesn't verify it (error code %d)", m->error_code);
  return 0;
}

array(Test) x509_tests()
{
  array(Test) res = ({});

  // Self-signed certificates for each key type and hash.
  foreach(sort(indices(key_hashes)), string sig_type) {
    if (!pike_keys[base_type(sig_type)]) continue;
    foreach(key_hashes[sig_type], string|zero sig_hash)
      res += lambda(string type, string|zero hash) {
      Crypto.Sign.State key = signer(type, pike_keys[base_type(type)]);
      string name = key_file(base_type(type));
      return ({ Test("X.509", sprintf("%s self-signed%s", type,
                                      hash ? " with " + hash : ""),
        lambda() {
          string cert = Standards.X509.make_selfsigned_certificate(
            key, 86400, ([ "commonName": "Pike interop" ]), ([]),
            pike_hash(hash));
          save("pike.pem", Standards.PEM.build("CERTIFICATE", cert));
          return openssl_ok(({ "verify", "-CAfile", file("pike.pem"),
                               file("pike.pem") }), ": OK") ||
            openssl_ok(({ "x509", "-in", file("pike.pem"), "-noout",
                          "-subject" }), "CN=Pike interop");
        },
        lambda() {
          rm(file("openssl.der"));
          [int code, string output] =
            run_openssl(({ "req", "-x509", "-new",
                           "-key", file("openssl-" + name + ".pem"),
                           "-subj", "/CN=OpenSSL interop", "-days", "1",
                           "-outform", "DER", "-out", file("openssl.der") }) +
                        openssl_sign_options(type, hash));
          if (code) return "OpenSSL failed: " + first_error(output);
          string cert = load("openssl.der");
          Standards.X509.TBSCertificate tbs =
            Standards.X509.decode_certificate(cert);
          if (!tbs) return "Pike can't decode it";
          if (tbs->keyinfo->get_der() != openssl_pub[base_type(type)])
            return "Different public key";
          return pike_verify(({ cert }), cert);
        }) });
    }(sig_type, sig_hash);
  }

  // A certificate for each key type, signed by an RSA CA.
  Crypto.RSA.State pike_ca_key = Crypto.RSA()->generate_key(2048);
  string pike_ca = Standards.X509.make_root_certificate(
    pike_ca_key, 86400, ([ "commonName": "Pike interop CA" ]));
  save("pike-ca.pem", Standards.PEM.build("CERTIFICATE", pike_ca));
  run_openssl(({ "req", "-x509", "-new", "-newkey", "rsa:2048", "-nodes",
                 "-keyout", file("openssl-ca.key"), "-subj",
                 "/CN=OpenSSL interop CA", "-days", "1",
                 "-out", file("openssl-ca.pem") }));
  foreach(sort(indices(pike_keys)), string key_type) res += lambda(string type) {
    Crypto.Sign.State key = pike_keys[type];
    string name = key_file(type);
    return ({ Test("X.509", type + " signed by an RSA CA",
      lambda() {
        string cert = Standards.X509.make_site_certificate(
          Standards.X509.decode_certificate(pike_ca), pike_ca_key, key,
          86400, ([ "commonName": "localhost" ]));
        save("pike.pem", Standards.PEM.build("CERTIFICATE", cert));
        return openssl_ok(({ "verify", "-CAfile", file("pike-ca.pem"),
                             file("pike.pem") }), ": OK");
      },
      lambda() {
        rm(file("openssl.der"));
        string err =
          openssl_ok(({ "req", "-new", "-key", file("openssl-" + name + ".pem"),
                        "-subj", "/CN=localhost", "-out", file("openssl.csr") }))||
          openssl_ok(({ "x509", "-req", "-in", file("openssl.csr"),
                        "-CA", file("openssl-ca.pem"),
                        "-CAkey", file("openssl-ca.key"), "-set_serial", "4711",
                        "-days", "1", "-outform", "DER",
                        "-out", file("openssl.der") }));
        if (err) return err;
        string ca = Standards.PEM.Messages(load("openssl-ca.pem"))->
          get_certificate();
        return pike_verify(({ load("openssl.der") }), ca);
      }) });
  }(key_type);

  // Extensions.
  res += ({ Test("X.509", "extensions",
    lambda() {
      // subjectAltName with a dNSName [2] and an iPAddress [7].
      Object dns = IA5String("localhost");
      dns->cls = 2;
      dns->tag = 2;
      Object ip = OctetString("\177\0\0\1");
      ip->cls = 2;
      ip->tag = 7;
      Identifier san_id = Standards.PKCS.Identifiers.ce_ids->subjectAltName;
      string cert = Standards.X509.make_site_certificate(
        Standards.X509.decode_certificate(pike_ca), pike_ca_key,
        pike_keys->RSA, 86400, ([ "commonName": "localhost" ]),
        ([ san_id: Standards.X509.make_extension(
                     san_id, Sequence(({ dns, ip }))) ]));
      save("pike.pem", Standards.PEM.build("CERTIFICATE", cert));
      [int code, string output] =
        run_openssl(({ "x509", "-in", file("pike.pem"), "-noout", "-ext",
                       "subjectAltName,keyUsage,basicConstraints" }));
      if (code) return "OpenSSL failed: " + first_error(output);
      foreach(({ "DNS:localhost", "IP Address:127.0.0.1",
                 "Digital Signature", "CA:FALSE" }), string expected) {
        if (!has_value(output, expected)) return "OpenSSL lacks " + expected;
      }
      return 0;
    },
    lambda() {
      string err =
        openssl_ok(({ "req", "-x509", "-new",
                      "-key", file("openssl-RSA.pem"),
                      "-subj", "/CN=localhost", "-days", "1",
                      "-addext", "subjectAltName=DNS:localhost,DNS:*.example.com,"
                      "IP:127.0.0.1,IP:::1,email:user@example.com,"
                      "URI:https://example.com/",
                      "-addext", "keyUsage=critical,digitalSignature,"
                      "keyEncipherment",
                      "-addext", "extendedKeyUsage=serverAuth,clientAuth",
                      "-addext", "basicConstraints=critical,CA:TRUE,pathlen:2",
                      "-outform", "DER", "-out", file("openssl.der") }));
      if (err) return err;
      Standards.X509.TBSCertificate tbs =
        Standards.X509.decode_certificate(load("openssl.der"));
      if (!tbs) return "Pike can't decode it";
      array got = ({
        tbs->ext_subjectAltName_dNSName,
        tbs->ext_subjectAltName_iPAddress,
        tbs->ext_subjectAltName_rfc822Name,
        tbs->ext_subjectAltName_uniformResourceIdentifier,
        tbs->ext_keyUsage,
        sizeof(tbs->ext_extKeyUsage || ({})),
        tbs->ext_basicConstraints_cA,
        tbs->ext_basicConstraints_pathLenConstraint,
      });
      array expected = ({
        ({ "localhost", "*.example.com" }),
        ({ "\177\0\0\1", "\0" * 15 + "\1" }),
        ({ "user@example.com" }),
        ({ "https://example.com/" }),
        Standards.X509.KU_digitalSignature |
        Standards.X509.KU_keyEncipherment,
        2, 1, 3,
      });
      if (!equal(got, expected))
        return sprintf("Pike read %O", got);
      return 0;
    }) });
  return res;
}

// Main

string run_direction(function(:string|zero) f)
{
  log = ({});
  string res;
  if (mixed err = catch { res = f(); }) {
    res = "Pike error: " + (describe_error(err) / "\n")[0];
    if (verbose) log += ({ describe_backtrace(err) });
  }
  return res || "ok";
}

int main(int argc, array(string) argv)
{
  multiset(string) sections = (< "asn1", "pkcs", "x509" >);
  string filter_text;
  int(0..1) keep;

  foreach(Getopt.find_all_options(argv, ({
      ({ "openssl", Getopt.HAS_ARG, ({ "--openssl" }) }),
      ({ "sections", Getopt.HAS_ARG, ({ "--sections" }) }),
      ({ "filter", Getopt.HAS_ARG, ({ "--filter" }) }),
      ({ "verbose", Getopt.NO_ARG, ({ "-v", "--verbose" }) }),
      ({ "keep", Getopt.NO_ARG, ({ "--keep" }) }),
      ({ "help", Getopt.NO_ARG, ({ "-h", "--help" }) }),
    })), array(string) opt) {
    switch(opt[0]) {
    case "openssl": openssl = opt[1]; break;
    case "sections": sections = (multiset)(opt[1] / ","); break;
    case "filter": filter_text = opt[1]; break;
    case "verbose": verbose = 1; break;
    case "keep": keep = 1; break;
    case "help":
      write("Usage: %s [--openssl=PATH] [--sections=asn1,pkcs,x509]\n"
            "  [--filter=TEXT] [--verbose] [--keep]\n", argv[0]);
      return 0;
    }
  }

  [int code, string version_output] = run_openssl(({ "version" }));
  if (code) exit(1, "Can't run %O.\n", openssl);
  write("Pike %s, %s\n", version(), string_trim(version_output));

  dir = combine_path(getenv("TMPDIR") || "/tmp",
                     sprintf("pike-standards-interop-%d", getpid()));
  mkdir(dir);

  array(Test) tests = ({});
  if (sections->asn1) tests += asn1_tests();
  if (sections->pkcs || sections->x509) {
    write("Generating keys in %s...\n", dir);
    make_keys();
    if (sections->pkcs) tests += pkcs_tests();
    if (sections->x509) tests += x509_tests();
  }
  if (filter_text) {
    tests = filter(tests, lambda(Test t) {
        return has_value(t->name, filter_text);
      });
  }

  int failures, not_applicable;
  string section;
  foreach(tests, Test test) {
    if (test->section != section) {
      section = test->section;
      write("\n%s\n", section);
    }
    array(string) results = ({});
    array(array(string)) logs = ({});
    foreach(({ test->pike_writes, test->pike_reads }),
            function(:string|zero) f) {
      results += ({ run_direction(f) });
      logs += ({ log });
    }
    array(string) status = map(results, lambda(string r) {
        return (r == "ok") ? "ok" : has_prefix(r, "n/a") ? "n/a" : "FAIL";
      });
    write("  %-44s Pike writes: %-4s Pike reads: %s\n", test->name,
          status[0], status[1]);
    foreach(results; int i; string r) {
      if (r == "ok") continue;
      if (has_prefix(r, "n/a")) {
        not_applicable++;
        if (verbose) write("      %s: %s\n", i ? "Pike reads" : "Pike writes", r);
        continue;
      }
      failures++;
      write("      %s: %s\n", i ? "Pike reads" : "Pike writes",
            string_trim(r));
      if (verbose) write("%{        %s\n%}", logs[i]);
    }
  }

  write("\n%d tests, %d directions failed, %d not applicable.\n",
        sizeof(tests), failures, not_applicable);
  if (keep) {
    write("The files are in %s.\n", dir);
  } else {
    Stdio.recursive_rm(dir);
  }
  return failures ? 1 : 0;
}
