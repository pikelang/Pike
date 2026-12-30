#pike __REAL_VERSION__
#require constant(SSL.Cipher)

//! Interoperability test of the SSL module with OpenSSL.
//!
//! Finds the cipher suites, key exchange groups and signature
//! algorithms that both Pike and the OpenSSL command line tool
//! support, and for each of them makes an HTTP request with Pike as
//! the server and @tt{openssl s_client@} as the client, and then with
//! @tt{openssl s_server@} as the server and Pike as the client. It
//! also tests client certificates with each type of key, also when it
//! differs from the server's (@rfc{5246:7.4.8@}).
//!
//! @code
//!   pike tools/tls/openssl_interop.pike [options]
//! @endcode
//!
//! Options:
//! @dl
//!   @item --openssl=PATH
//!     The @tt{openssl@} binary. Defaults to @tt{openssl@} in
//!     @tt{PATH@}. OpenSSL 3.5 or later is needed for the post-quantum
//!     groups.
//!   @item --versions=1.0,1.1,1.2,1.3
//!     The TLS versions to test the cipher suites with. Defaults to
//!     1.2 and 1.3. OpenSSL only allows TLS 1.0 and 1.1 at security
//!     level 0, which the test uses.
//!   @item --sections=defaults,suites,groups,sigalgs,clientcerts
//!     The kinds of tests to run. Defaults to all of them.
//!   @item --filter=TEXT
//!     Only run the tests whose name contains @tt{TEXT@}.
//!   @item --verbose, -v
//!     Show the OpenSSL commands, and their output for failed tests.
//!   @item --keep
//!     Keep the directory with the keys and certificates.
//! @enddl
//!
//! Exits with 0 if all tests passed, and 1 otherwise.
//!
//! @note
//!   Only the algorithms that both sides list are tested. The ones
//!   that only one side supports are listed with @tt{--verbose@}.

import SSL.Constants;

constant REQUEST = "GET / HTTP/1.0\r\nHost: localhost\r\n\r\n";
constant PIKE_RESPONSE_BODY = "pike-interop-ok";
constant PSK_IDENTITY = "pike-interop";
constant PSK_HINT = "pike-interop-hint";
constant PSK_KEY = "0123456789abcdef0123456789abcdef";
constant TIMEOUT = 20.0;

//! The IANA codes of the group names that OpenSSL uses.
constant OPENSSL_GROUPS = ([
  "secp256r1": GROUP_secp256r1,
  "secp384r1": GROUP_secp384r1,
  "secp521r1": GROUP_secp521r1,
  "x25519": GROUP_x25519,
  "x448": GROUP_x448,
  "brainpoolP256r1": GROUP_brainpoolP256r1,
  "brainpoolP384r1": GROUP_brainpoolP384r1,
  "brainpoolP512r1": GROUP_brainpoolP512r1,
  "brainpoolP256r1tls13": 31,
  "brainpoolP384r1tls13": 32,
  "brainpoolP512r1tls13": 33,
  "ffdhe2048": GROUP_ffdhe2048,
  "ffdhe3072": GROUP_ffdhe3072,
  "ffdhe4096": GROUP_ffdhe4096,
  "ffdhe6144": GROUP_ffdhe6144,
  "ffdhe8192": GROUP_ffdhe8192,
  "MLKEM512": GROUP_MLKEM512,
  "MLKEM768": GROUP_MLKEM768,
  "MLKEM1024": GROUP_MLKEM1024,
  "SecP256r1MLKEM768": GROUP_SecP256r1MLKEM768,
  "X25519MLKEM768": GROUP_X25519MLKEM768,
  "SecP384r1MLKEM1024": GROUP_SecP384r1MLKEM1024,
]);

//! The IANA codes of the signature scheme names that OpenSSL uses.
constant OPENSSL_SIGALGS = ([
  "rsa_pkcs1_sha1": 0x0201,
  "dsa_sha1": 0x0202,
  "ecdsa_sha1": 0x0203,
  "rsa_pkcs1_sha224": 0x0301,
  "dsa_sha224": 0x0302,
  "ecdsa_sha224": 0x0303,
  "rsa_pkcs1_sha256": 0x0401,
  "dsa_sha256": 0x0402,
  "ecdsa_secp256r1_sha256": 0x0403,
  "rsa_pkcs1_sha384": 0x0501,
  "dsa_sha384": 0x0502,
  "ecdsa_secp384r1_sha384": 0x0503,
  "rsa_pkcs1_sha512": 0x0601,
  "dsa_sha512": 0x0602,
  "ecdsa_secp521r1_sha512": 0x0603,
  "rsa_pss_rsae_sha256": 0x0804,
  "rsa_pss_rsae_sha384": 0x0805,
  "rsa_pss_rsae_sha512": 0x0806,
  "ed25519": 0x0807,
  "ed448": 0x0808,
  "rsa_pss_pss_sha256": 0x0809,
  "rsa_pss_pss_sha384": 0x080a,
  "rsa_pss_pss_sha512": 0x080b,
  "ecdsa_brainpoolP256r1tls13_sha256": 0x081a,
  "ecdsa_brainpoolP384r1tls13_sha384": 0x081b,
  "ecdsa_brainpoolP512r1tls13_sha512": 0x081c,
  "mldsa44": 0x0904,
  "mldsa65": 0x0905,
  "mldsa87": 0x0906,
]);

//! The signature schemes allowed in TLS 1.3 (RFC 8446 4.2.3).
constant TLS13_SIGALGS = (<
  0x0403, 0x0503, 0x0603, 0x0804, 0x0805, 0x0806, 0x0807, 0x0808,
  0x0809, 0x080a, 0x080b, 0x081a, 0x081b, 0x081c, 0x0904, 0x0905, 0x0906,
>);

//! The key needed for a signature scheme. Those not listed need keys
//! that the test can't make (RSA-PSS, brainpool and ML-DSA keys).
constant SIGALG_KEYS = ([
  0x0201: "rsa", 0x0301: "rsa", 0x0401: "rsa", 0x0501: "rsa", 0x0601: "rsa",
  0x0804: "rsa", 0x0805: "rsa", 0x0806: "rsa",
  0x0202: "dsa", 0x0302: "dsa", 0x0402: "dsa", 0x0502: "dsa", 0x0602: "dsa",
  0x0203: "p256", 0x0303: "p256", 0x0403: "p256",
  0x0503: "p384", 0x0603: "p521",
  0x0807: "ed25519", 0x0808: "ed448",
]);

//! The key, or @expr{"psk"@} or @expr{"anon"@} if there's no
//! certificate, for the key exchange of a cipher suite.
constant KE_KEYS = ([
  KE_rsa: "rsa", KE_rsa_fips: "rsa", KE_rsa_export: "rsa",
  KE_dhe_rsa: "rsa", KE_ecdhe_rsa: "rsa", KE_rsa_psk: "rsa",
  KE_dhe_dss: "dsa",
  KE_ecdhe_ecdsa: "p256",
  KE_psk: "psk", KE_dhe_psk: "psk", KE_ecdhe_psk: "psk",
  KE_dh_anon: "anon", KE_ecdh_anon: "anon",
  KE_tls13: "p256",
]);

//! The key exchanges that use a pre-shared key.
constant PSK_KES = (< KE_psk, KE_dhe_psk, KE_ecdhe_psk, KE_rsa_psk >);

//! All the TLS 1.3 cipher suites, by their OpenSSL names.
constant TLS13_SUITES = ({
  "TLS_AES_128_GCM_SHA256", "TLS_AES_256_GCM_SHA384",
  "TLS_CHACHA20_POLY1305_SHA256", "TLS_AES_128_CCM_SHA256",
  "TLS_AES_128_CCM_8_SHA256",
});

constant VERSIONS = ([
  "1.0": PROTOCOL_TLS_1_0, "1.1": PROTOCOL_TLS_1_1,
  "1.2": PROTOCOL_TLS_1_2, "1.3": PROTOCOL_TLS_1_3,
]);

constant OPENSSL_VERSION_FLAGS = ([
  PROTOCOL_TLS_1_0: "-tls1", PROTOCOL_TLS_1_1: "-tls1_1",
  PROTOCOL_TLS_1_2: "-tls1_2", PROTOCOL_TLS_1_3: "-tls1_3",
]);

string openssl = "openssl";
int verbose;
string dir;

//! The keys, and the files with them and their certificates, by key
//! type.
mapping(string:Crypto.Sign.State) keys = ([]);
mapping(string:string(8bit)) certs = ([]);
string(8bit) ca_cert;

//! A test: one set of algorithms, run in both directions.
class Test
{
  string section;
  string name;
  ProtocolVersion version;
  //! The key type for the server, or @expr{"psk"@} or @expr{"anon"@}.
  string key = "rsa";
  //! Whether the key exchange uses a pre-shared key.
  int(0..1) psk;
  //! The key type for the client certificate, if any.
  string client_key;

  int suite;
  string openssl_suite;
  int group;
  string openssl_group;
  int sigalg;
  string openssl_sigalg;

  protected void create(mapping(string:mixed) m)
  {
    foreach(m; string field; mixed value) {
      this[field] = value;
    }
  }

  int(0..1) has_certificate()
  {
    return (key != "psk") && (key != "anon");
  }
}

//! The result of a test in one direction.
class Result
{
  int(0..1) ok;
  string reason = "";
  array(string) command = ({});
  string output = "";
}

// Key and certificate generation

//! Writes a key in a format that OpenSSL reads.
string(7bit) openssl_private_key(string type, Crypto.Sign.State key)
{
  switch(type) {
  case "rsa":
    return Standards.PEM.build("RSA PRIVATE KEY",
                               Standards.PKCS.RSA.private_key(key));
  case "dsa":
    // OpenSSL's DSAPrivateKey has a version first, unlike
    // Standards.PKCS.DSA.private_key().
    Crypto.DSA.State dsa = [object(Crypto.DSA.State)]key;
    return Standards.PEM.build(
      "DSA PRIVATE KEY",
      Standards.ASN1.Types.Sequence(
        map(({ 0, dsa->get_p(), dsa->get_q(), dsa->get_g(),
               dsa->get_y(), dsa->get_x() }),
            Standards.ASN1.Types.Integer))->get_der());
  case "p256": case "p384": case "p521":
    return Standards.PEM.build("EC PRIVATE KEY",
                               Standards.PKCS.ECDSA.private_key(key));
  case "ed25519": case "ed448":
    // RFC 8410 7: a PKCS#8 PrivateKeyInfo with the private key in an
    // OCTET STRING.
    return Standards.PEM.build(
      "PRIVATE KEY",
      Standards.ASN1.Types.Sequence(({
        Standards.ASN1.Types.Integer(0),
        Standards.ASN1.Types.Sequence(({
          Standards.ASN1.Types.Identifier(1, 3, 101,
                                          (type == "ed25519") ? 112 : 113),
        })),
        Standards.ASN1.Types.OctetString(
          Standards.ASN1.Types.OctetString(key->get_private_key())->
          get_der()),
      }))->get_der());
  }
  error("Unknown key type %O.\n", type);
}

//! Makes a CA, and a key and certificate signed by it for each key
//! type, and writes them to @[dir] for OpenSSL.
void make_keys()
{
  mapping(string:function(:Crypto.Sign.State)) generators = ([
    "rsa": lambda() { return Crypto.RSA()->generate_key(2048); },
    "dsa": lambda() { return Crypto.DSA()->generate_key(2048, 256); },
#if constant(Crypto.ECC.Curve)
    "p256": lambda() { return Crypto.ECC.SECP_256R1.ECDSA()->generate_key(); },
    "p384": lambda() { return Crypto.ECC.SECP_384R1.ECDSA()->generate_key(); },
    "p521": lambda() { return Crypto.ECC.SECP_521R1.ECDSA()->generate_key(); },
#endif
#if constant(Crypto.ECC.Curve25519)
    "ed25519": lambda() {
      return Crypto.ECC.Curve25519.EdDSA()->generate_key();
    },
#endif
#if constant(Crypto.ECC.Curve448)
    "ed448": lambda() { return Crypto.ECC.Curve448.EdDSA()->generate_key(); },
#endif
  ]);

  Crypto.Sign.State ca_key = Crypto.RSA()->generate_key(2048);
  ca_cert = Standards.X509.make_root_certificate(
    ca_key, 86400, ([ "commonName": "Pike OpenSSL interop CA" ]));
  Standards.X509.TBSCertificate ca = Standards.X509.decode_certificate(ca_cert);
  Stdio.write_file(dir + "/ca.pem", Standards.PEM.build("CERTIFICATE",
                                                       ca_cert));

  foreach(generators; string type; function(:Crypto.Sign.State) generate) {
    Crypto.Sign.State key = generate();
    keys[type] = key;
    certs[type] = Standards.X509.make_site_certificate(
      ca, ca_key, key, 86400, ([ "commonName": "localhost" ]));
    Stdio.write_file(dir + "/" + type + ".key",
                     openssl_private_key(type, key));
    Stdio.write_file(dir + "/" + type + ".pem",
                     Standards.PEM.build("CERTIFICATE", certs[type]));
  }
}

// What the two sides support

//! Runs an OpenSSL command, and returns its output, or 0 if it failed.
string|zero run_openssl(array(string) args)
{
  mapping(string:string|int) res;
  if (catch { res = Process.run(({ openssl }) + args); }) return 0;
  if (res->exitcode) return 0;
  return [string]res->stdout;
}

//! OpenSSL's cipher suites: code to name, and the lowest TLS version.
mapping(int:array(string|int)) openssl_suites()
{
  mapping(int:array(string|int)) res = ([]);
  // NB: The TLS 1.3 suites must be listed, or only the default ones
  //     are included.
  string ciphers = run_openssl(({ "ciphers", "-V", "-ciphersuites",
                                  TLS13_SUITES * ":",
                                  "ALL:COMPLEMENTOFALL:@SECLEVEL=0" })) || "";
  foreach(ciphers / "\n", string line) {
    if (sscanf(line, "%*[ ]0x%x,0x%x - %s %s %*s",
               int hi, int lo, string name, string min_version) == 6) {
      int version = ([
        "SSLv3": PROTOCOL_TLS_1_0, "TLSv1": PROTOCOL_TLS_1_0,
        "TLSv1.2": PROTOCOL_TLS_1_2, "TLSv1.3": PROTOCOL_TLS_1_3,
      ])[String.trim(min_version)] || PROTOCOL_TLS_1_2;
      res[hi << 8 | lo] = ({ String.trim(name), version });
    }
  }
  return res;
}

//! A list of names from @tt{openssl list@}, or @[fallback] if the
//! OpenSSL version doesn't have that list.
array(string) openssl_list(string what, array(string) fallback)
{
  string|zero list = run_openssl(({ "list", what }));
  if (!list) return fallback;
  return String.trim(list) / ":" - ({ "" });
}

//! The cipher suites that Pike supports. NB: Not from
//! @[SSL.Context.get_suites()], which leaves out the PSK suites.
array(int) pike_suites()
{
  return indices(CIPHER_SUITES);
}

// Running the tests

//! A Pike context for a test.
class InteropContext
{
  inherit SSL.Context;

  int(0..1) use_psk;

  optional string(8bit) get_psk_hint()
  {
    return use_psk ? PSK_HINT : 0;
  }

  optional string(8bit) get_psk_id(string(8bit) hint)
  {
    return use_psk ? PSK_IDENTITY : 0;
  }

  optional string(8bit) get_psk(string(8bit) id)
  {
    return (use_psk && (id == PSK_IDENTITY)) ?
      String.hex2string(PSK_KEY) : 0;
  }
}

InteropContext make_context(Test test, int(0..1) is_server)
{
  InteropContext ctx = InteropContext();
  ctx->supported_versions = ({ test->version });
  ctx->use_psk = test->psk;
  if (test->suite) {
    ctx->preferred_suites = ({ test->suite });
  } else {
    ctx->preferred_suites = ctx->get_suites(-1, 2, (<>));
  }
  if (test->group) {
    if (SSL.Constants.KEM_GROUPS[test->group]) {
      ctx->kem_groups = ({ test->group });
      ctx->ecc_curves = ({});
    } else {
      ctx->kem_groups = ({});
      ctx->ecc_curves = ({ test->group });
    }
  }
  if (test->sigalg) {
    ctx->signature_algorithms = ({ test->sigalg });
  }
  if (!is_server) {
    // OpenSSL uses 1024 bit DH groups for the cipher suites without
    // certificates, unless they have 256 bit keys.
    ctx->min_dh_bits = 1024;
  }
  if (is_server) {
    if (test->has_certificate()) {
      ctx->add_cert(keys[test->key], ({ certs[test->key], ca_cert }));
    }
  } else if (test->has_certificate()) {
    ctx->set_trusted_issuers(({ ({ ca_cert }) }));
    ctx->auth_level = AUTHLEVEL_require;
  }
  if (test->client_key) {
    if (is_server) {
      ctx->set_trusted_issuers(({ ({ ca_cert }) }));
      ctx->set_authorities(({ ca_cert }));
      ctx->auth_level = AUTHLEVEL_require;
    } else {
      ctx->add_cert(keys[test->client_key],
                    ({ certs[test->client_key], ca_cert }));
    }
  }
  return ctx;
}

//! The OpenSSL options for a test.
array(string) openssl_options(Test test, int(0..1) is_server)
{
  array(string) res = ({ OPENSSL_VERSION_FLAGS[test->version] });
  // Security level 0 allows the weak algorithms, which are tested
  // too.
  if (test->version < PROTOCOL_TLS_1_3) {
    res += ({ "-cipher", (test->openssl_suite || "ALL:COMPLEMENTOFALL") +
              ":@SECLEVEL=0" });
  } else {
    res += ({ "-cipher", "ALL:@SECLEVEL=0" });
    if (test->openssl_suite) res += ({ "-ciphersuites", test->openssl_suite });
  }
  if (test->openssl_group) res += ({ "-groups", test->openssl_group });
  if (test->openssl_sigalg) res += ({ "-sigalgs", test->openssl_sigalg });
  if (test->psk) {
    res += ({ "-psk", PSK_KEY });
    res += is_server ?
      ({ "-psk_hint", PSK_HINT, "-psk_identity", PSK_IDENTITY }) :
      ({ "-psk_identity", PSK_IDENTITY });
  }
  if (is_server) {
    if (test->has_certificate()) {
      res += ({ "-cert", dir + "/" + test->key + ".pem",
                "-key", dir + "/" + test->key + ".key" });
    } else {
      res += ({ "-nocert" });
    }
  } else if (test->has_certificate()) {
    res += ({ "-CAfile", dir + "/ca.pem", "-verify_return_error" });
  }
  if (test->client_key) {
    res += is_server ?
      ({ "-Verify", "1", "-CAfile", dir + "/ca.pem",
         "-verify_return_error" }) :
      ({ "-cert", dir + "/" + test->client_key + ".pem",
         "-key", dir + "/" + test->client_key + ".key" });
  }
  return res;
}

//! Starts an OpenSSL command, collecting its output in the returned
//! buffer. Its stdin gets @[input], and is then kept open.
array start_openssl(array(string) args, string input)
{
  Stdio.File out = Stdio.File();
  Stdio.File out_remote = out->pipe();
  Stdio.File in = Stdio.File();
  Stdio.File in_remote = in->pipe();
  Process.Process proc =
    Process.Process(({ openssl }) + args,
                    ([ "stdin": in_remote, "stdout": out_remote,
                       "stderr": out_remote ]));
  in_remote->close();
  out_remote->close();
  String.Buffer output = String.Buffer();
  array started = ({ proc, output, in, out, 0 });
  out->set_nonblocking(lambda(mixed id, string data) { output->add(data); },
                       0, lambda() { started[4] = 1; });
  in->write(input);
  return started;
}

//! An error thrown by a callback in the current test.
mixed backend_error;

//! Runs the backend until @[done] returns true, the time is up, or a
//! callback throws an error (see @[backend_error]).
int(0..1) wait_for(function(:int) done)
{
  int deadline = gethrtime() + (int)(TIMEOUT * 1000000);
  while (!done()) {
    if (backend_error || (gethrtime() > deadline)) return 0;
    if (mixed err = catch { Pike.DefaultBackend(0.05); }) {
      backend_error = err;
    }
  }
  return 1;
}

//! The reason for a failure in the Pike code, if any.
string|zero pike_error()
{
  if (!backend_error) return 0;
  return "Pike error: " + (describe_error(backend_error) / "\n")[0];
}

void stop_openssl(array started)
{
  [Process.Process proc, String.Buffer output, Stdio.File in,
   Stdio.File out] = started[..3];
  wait_for(lambda() { return proc->status(); });
  if (!proc->status()) proc->kill(signum("SIGKILL"));
  proc->wait();
  // The rest of the output, until end of file.
  wait_for(lambda() { return started[4]; });
  out->close();
  in->close();
}

//! The negotiated parameters of a connection. NB: The connection
//! object is destructed when the @[SSL.File] is closed.
mapping(string:int) connection_info(SSL.Connection conn)
{
  return ([
    "version": conn->version,
    "suite": conn->session->cipher_suite,
    "group": conn->key_share_group,
    "verified": !!(conn->session->cert_data &&
                   conn->session->cert_data->verified),
  ]);
}

//! Checks the negotiated parameters on the Pike side.
string|zero check_connection(Test test, mapping(string:int) info)
{
  if (info->version != test->version)
    return sprintf("Version %s", fmt_version(info->version));
  if (test->suite && (info->suite != test->suite))
    return sprintf("Suite %s", fmt_cipher_suite(info->suite));
  if (test->group && (test->version >= PROTOCOL_TLS_1_3) &&
      (info->group != test->group))
    return sprintf("Group %s", fmt_constant(info->group, "GROUP"));
  return 0;
}

//! A summary of an OpenSSL error in its output.
string openssl_error(string output)
{
  foreach(output / "\n", string line) {
    if (has_value(line, ":error:") || has_value(line, "alert")) {
      array(string) parts = line / ":";
      return "OpenSSL: " + (sizeof(parts) > 5 ? parts[5..] * ":" : line);
    }
  }
  return "";
}

//! Pike as the server, @tt{openssl s_client@} as the client.
Result run_pike_server(Test test)
{
  Result res = Result();
  InteropContext ctx = make_context(test, 1);
  string request = "";
  SSL.File ssl;
  mapping(string:int) conn;
  int(0..1) responded;
  Stdio.Port port;
  port = Stdio.Port(0, lambda() {
      Stdio.File f = port->accept();
      if (!f || ssl) return;
      ssl = SSL.File(f, ctx);
      ssl->set_nonblocking(lambda(mixed id, string data) {
          request += data;
          if (!responded && has_value(request, "\r\n\r\n")) {
            responded = 1;
            conn = connection_info(ssl->query_connection());
            ssl->write("HTTP/1.0 200 OK\r\nContent-Type: text/plain\r\n\r\n" +
                       PIKE_RESPONSE_BODY + "\n");
            ssl->close();
          }
        }, 0, lambda() { ssl->close(); });
      ssl->accept();
    }, "127.0.0.1");
  int portno = (int)(port->query_address() / " ")[-1];

  res->command = ({ "s_client", "-connect", "127.0.0.1:" + portno,
                    "-servername", "localhost", "-ign_eof" }) +
    openssl_options(test, 0);
  array started = start_openssl(res->command, REQUEST);
  stop_openssl(started);
  port->close();
  res->output = ([object(String.Buffer)]started[1])->get();

  if (string error = pike_error()) {
    res->reason = error;
  } else if (!conn) {
    res->reason = "Handshake failed. " + openssl_error(res->output);
  } else if (string error = check_connection(test, conn)) {
    res->reason = error;
  } else if (!has_value(res->output, PIKE_RESPONSE_BODY)) {
    res->reason = "No response. " + openssl_error(res->output);
  } else if (test->has_certificate() &&
             !has_value(res->output, "Verify return code: 0 (ok)")) {
    res->reason = "OpenSSL didn't verify the certificate";
  } else if (test->client_key && !conn->verified) {
    res->reason = "Pike didn't verify the client certificate";
  } else {
    res->ok = 1;
  }
  return res;
}

//! @tt{openssl s_server@} as the server, Pike as the client.
Result run_pike_client(Test test)
{
  Result res = Result();
  res->command = ({ "s_server", "-accept", "127.0.0.1:0", "-naccept", "1",
                    "-www" }) + openssl_options(test, 1);
  array started = start_openssl(res->command, "");
  String.Buffer output = [object(String.Buffer)]started[1];
  int portno;
  wait_for(lambda() {
      return sscanf(output->get_copy(), "%*sACCEPT 127.0.0.1:%d", portno) == 2;
    });

  mapping(string:int) conn;
  string response = "";
  int(0..1) closed;
  if (portno) {
    Stdio.File f = Stdio.File();
    if (f->connect("127.0.0.1", portno)) {
      SSL.File ssl = SSL.File(f, make_context(test, 0));
      ssl->set_nonblocking(lambda(mixed id, string data) {
          response += data;
        }, lambda() {
          if (!conn) {
            conn = connection_info(ssl->query_connection());
            ssl->write(REQUEST);
          }
        }, lambda() {
          closed = 1;
          ssl->close();
        });
      ssl->connect("localhost");
      // NB: s_server exits after the connection (-naccept 1), also if
      //     the handshake failed.
      Process.Process proc = [object(Process.Process)]started[0];
      wait_for(lambda() { return closed || proc->status(); });
      if (!closed) ssl->close();
    }
  }
  stop_openssl(started);
  res->output = output->get();

  if (string error = pike_error()) {
    res->reason = error;
  } else if (!portno) {
    res->reason = "OpenSSL didn't start. " + openssl_error(res->output);
  } else if (!conn) {
    res->reason = "Handshake failed. " + openssl_error(res->output);
  } else if (string error = check_connection(test, conn)) {
    res->reason = error;
  } else if (!has_prefix(lower_case(response), "http/1.0 200 ok")) {
    res->reason = "No response. " + openssl_error(res->output);
  } else if (test->has_certificate() && !conn->verified) {
    res->reason = "Pike didn't verify the certificate";
  } else if (test->client_key &&
             !has_value(response, "\nClient certificate\n")) {
    // NB: s_server -www lists the client certificate in the response.
    res->reason = "OpenSSL didn't get the client certificate";
  } else {
    res->ok = 1;
  }
  return res;
}

// The tests

array(Test) make_tests(multiset(string) sections, array(ProtocolVersion) versions)
{
  array(Test) tests = ({});

  mapping(int:array(string|int)) ossl_suites = openssl_suites();
  array(int) suites = pike_suites();
  mapping(string:int) ossl_suite_codes =
    mkmapping(column(values(ossl_suites), 0), indices(ossl_suites));

  array(string) ossl_groups =
    openssl_list("-tls-groups",
                 ({ "secp256r1", "secp384r1", "secp521r1", "x25519", "x448" }));
  array(int) pike_groups = SSL.Context()->kem_groups +
    reverse(sort(indices(ECC_CURVES)));

  array(string) ossl_sigalgs =
    openssl_list("-tls-signature-algorithms",
                 ({ "rsa_pss_rsae_sha256", "rsa_pkcs1_sha256",
                    "ecdsa_secp256r1_sha256" }));
  array(int) pike_sigalgs = SSL.Context()->get_signature_algorithms();

  if (verbose) {
    write("Only supported by Pike:\n  Suites: %s\n  Groups: %s\n"
          "  Signature algorithms: %s\n",
          fmt_cipher_suite(filter(suites, lambda(int s) {
                return !ossl_suites[s];
              })[*]) * ", ",
          fmt_constant((pike_groups - OPENSSL_GROUPS[ossl_groups[*]])[*],
                       "GROUP") * ", ",
          sprintf("0x%04x", (pike_sigalgs -
                             OPENSSL_SIGALGS[ossl_sigalgs[*]])[*]) * ", ");
    write("Only supported by OpenSSL:\n  Suites: %s\n  Groups: %s\n"
          "  Signature algorithms: %s\n\n",
          column(filter(values(ossl_suites), lambda(array(string|int) s) {
                return !has_value(suites, ossl_suite_codes[s[0]]);
              }), 0) * ", ",
          filter(ossl_groups, lambda(string g) {
              return !has_value(pike_groups, OPENSSL_GROUPS[g]);
            }) * ", ",
          filter(ossl_sigalgs, lambda(string s) {
              return !has_value(pike_sigalgs, OPENSSL_SIGALGS[s]);
            }) * ", ");
  }

  if (sections->defaults) {
    foreach(({ PROTOCOL_TLS_1_3, PROTOCOL_TLS_1_2 }), ProtocolVersion v) {
      tests += ({ Test(([ "section": "Defaults", "version": v,
                          "name": "default settings" ])) });
    }
  }

  if (sections->suites) {
    foreach(versions, ProtocolVersion v) {
      foreach(sort(suites), int suite) {
        array(string|int) ossl = ossl_suites[suite];
        if (!ossl) continue;
        int ke = CIPHER_SUITES[suite][0];
        if ((v >= PROTOCOL_TLS_1_3) != (ke == KE_tls13)) continue;
        if (v < [int]ossl[1]) continue;
        string key = KE_KEYS[ke];
        if (!key || (has_certificate_key(key) && !keys[key])) continue;
        tests += ({ Test(([ "section": "Cipher suites", "version": v,
                            "name": fmt_cipher_suite(suite),
                            "suite": suite, "openssl_suite": ossl[0],
                            "key": key, "psk": PSK_KES[ke] ])) });
      }
    }
  }

  if (sections->groups) {
    foreach(ossl_groups, string name) {
      int group = OPENSSL_GROUPS[name];
      if (!group || !has_value(pike_groups, group)) continue;
      tests += ({ Test(([ "section": "Key exchange groups",
                          "version": PROTOCOL_TLS_1_3, "name": name,
                          "group": group, "openssl_group": name,
                          "key": "p256" ])) });
      if (KEM_GROUPS[group]) continue;
      // TLS 1.2 ECDHE. NB: With an RSA certificate, since an ECDSA
      // certificate's curve must also be among the groups.
      int suite = TLS_ecdhe_rsa_with_aes_128_gcm_sha256;
      if (!ossl_suites[suite] || !has_value(suites, suite)) continue;
      tests += ({ Test(([ "section": "Key exchange groups",
                          "version": PROTOCOL_TLS_1_2, "name": name,
                          "group": group, "openssl_group": name,
                          "suite": suite,
                          "openssl_suite": ossl_suites[suite][0],
                          "key": "rsa" ])) });
    }
  }

  if (sections->sigalgs) {
    foreach(({ PROTOCOL_TLS_1_3, PROTOCOL_TLS_1_2 }), ProtocolVersion v) {
      foreach(ossl_sigalgs, string name) {
        int sigalg = OPENSSL_SIGALGS[name];
        if (!sigalg || !has_value(pike_sigalgs, sigalg)) continue;
        if ((v >= PROTOCOL_TLS_1_3) && !TLS13_SIGALGS[sigalg]) continue;
        string key = SIGALG_KEYS[sigalg];
        if (!key || !keys[key]) continue;
        tests += ({ Test(([ "section": "Signature algorithms",
                            "version": v, "name": name,
                            "sigalg": sigalg, "openssl_sigalg": name,
                            "key": key ])) });
      }
    }
  }

  if (sections->clientcerts) {
    // The CertificateVerify is signed with the client certificate's
    // key, which in TLS 1.0-1.2 needn't be of the same type as the
    // server's, the one of the suite (RFC 5246 7.4.8). TLS 1.0 has no
    // signature_algorithms extension, and the hash is fixed.
    foreach(({ PROTOCOL_TLS_1_3, PROTOCOL_TLS_1_2, PROTOCOL_TLS_1_0 }),
            ProtocolVersion v) {
      // NB: The server's key doesn't matter for the client's
      //     signature in TLS 1.3.
      array(string) server_keys =
        (v >= PROTOCOL_TLS_1_3) ? ({ "p256" }) : ({ "rsa", "p256" });
      foreach(server_keys, string server_key) {
        if (!keys[server_key]) continue;
        foreach(({ "rsa", "dsa", "p256", "p384", "ed25519", "ed448" }),
                string client_key) {
          if (!keys[client_key]) continue;
          // No DSA in TLS 1.3 (RFC 8446 4.2.3), and no EdDSA before
          // TLS 1.2 (RFC 8422 5.4).
          if ((v >= PROTOCOL_TLS_1_3) && (client_key == "dsa")) continue;
          if ((v < PROTOCOL_TLS_1_2) && has_prefix(client_key, "ed"))
            continue;
          tests += ({ Test(([ "section": "Client certificates",
                              "version": v,
                              "name": sprintf("server %s, client %s",
                                              server_key, client_key),
                              "key": server_key,
                              "client_key": client_key ])) });
        }
      }
    }
  }
  return tests;
}

int(0..1) has_certificate_key(string key)
{
  return (key != "psk") && (key != "anon");
}

int main(int argc, array(string) argv)
{
  array(ProtocolVersion) versions = ({ PROTOCOL_TLS_1_2, PROTOCOL_TLS_1_3 });
  multiset(string) sections = (< "defaults", "suites", "groups", "sigalgs",
                                 "clientcerts" >);
  string filter_text;
  int(0..1) keep;

  foreach(Getopt.find_all_options(argv, ({
      ({ "openssl", Getopt.HAS_ARG, ({ "--openssl" }) }),
      ({ "versions", Getopt.HAS_ARG, ({ "--versions" }) }),
      ({ "sections", Getopt.HAS_ARG, ({ "--sections" }) }),
      ({ "filter", Getopt.HAS_ARG, ({ "--filter" }) }),
      ({ "verbose", Getopt.NO_ARG, ({ "-v", "--verbose" }) }),
      ({ "keep", Getopt.NO_ARG, ({ "--keep" }) }),
      ({ "help", Getopt.NO_ARG, ({ "-h", "--help" }) }),
    })), array(string) opt) {
    switch(opt[0]) {
    case "openssl": openssl = opt[1]; break;
    case "versions":
      versions = ({});
      foreach(opt[1] / ",", string v) {
        if (!VERSIONS[v]) exit(1, "Unknown TLS version %O.\n", v);
        versions += ({ VERSIONS[v] });
      }
      break;
    case "sections": sections = (multiset)(opt[1] / ","); break;
    case "filter": filter_text = opt[1]; break;
    case "verbose": verbose = 1; break;
    case "keep": keep = 1; break;
    case "help":
      write("Usage: %s [--openssl=PATH] [--versions=1.0,1.1,1.2,1.3]\n"
            "  [--sections=defaults,suites,groups,sigalgs,clientcerts]\n"
            "  [--filter=TEXT]"
            "  [--verbose] [--keep]\n", argv[0]);
      return 0;
    }
  }

  string|zero openssl_version = run_openssl(({ "version" }));
  if (!openssl_version) exit(1, "Can't run %O.\n", openssl);
  write("Pike %s, %s\n", version(), String.trim(openssl_version));

  dir = combine_path(getenv("TMPDIR") || "/tmp",
                     sprintf("pike-openssl-interop-%d", getpid()));
  mkdir(dir);
  write("Generating keys in %s...\n", dir);
  make_keys();

  array(Test) tests = make_tests(sections, versions);
  if (filter_text) {
    tests = filter(tests, lambda(Test t) {
        return has_value(fmt_version(t->version) + " " + t->name, filter_text);
      });
  }

  int failures, runs;
  string section;
  foreach(tests, Test test) {
    if (test->section != section) {
      section = test->section;
      write("\n%s\n", section);
    }
    backend_error = 0;
    Result server_result = run_pike_server(test);
    backend_error = 0;
    Result client_result = run_pike_client(test);
    array(Result) results = ({ server_result, client_result });
    runs += 2;
    write("  %-8s %-46s Pike server: %-4s Pike client: %s\n",
          fmt_version(test->version), test->name,
          results[0]->ok ? "ok" : "FAIL", results[1]->ok ? "ok" : "FAIL");
    foreach(results; int i; Result res) {
      if (res->ok) continue;
      failures++;
      write("      %s: %s\n", i ? "Pike client" : "Pike server",
            String.trim(res->reason));
      if (verbose) {
        write("        openssl %s\n%{        | %s\n%}",
              res->command * " ", String.trim(res->output) / "\n");
      }
    }
  }

  write("\n%d tests, %d handshakes, %d failed.\n",
        sizeof(tests), runs, failures);
  if (keep) {
    write("Keys and certificates are in %s.\n", dir);
  } else {
    Stdio.recursive_rm(dir);
  }
  return failures ? 1 : 0;
}
