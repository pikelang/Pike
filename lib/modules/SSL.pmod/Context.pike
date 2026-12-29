#pike __REAL_VERSION__
#pragma strict_types
#require constant(Crypto.Hash)

//! Keeps the state that is shared by all SSL-connections on a client,
//! or for one port on a server. It includes policy configuration,
//! the server or client certificate(s), the corresponding private key(s),
//! etc. It also includes the session cache.
//!
//! The defaults are usually suitable for a client, but for a server
//! some configuration is necessary.
//!
//! Typical use is to:
//! @ul
//!   @item
//!     Call @[add_cert()] with the certificates belonging to the server
//!     or client. Note that clients often don't have or need any
//!     certificates, and also that certificate-less server operation is
//!     possible, albeit discouraged and not enabled by default.
//!
//!     Suitable self-signed certificates can be created with
//!     @[Standards.X509.make_selfsigned_certificate()].
//!   @item
//!     Optionally call @[get_suites()] to get a set of cipher_suites
//!     to assign to @[preferred_suites]. This is only needed if the
//!     default set of suites from @expr{get_suites(128, 1)@} isn't
//!     satisfactory.
//! @endul
//!
//! The initialized @[Context] object is then passed to
//! @[File()->create()] or used as is embedded in @[Port].
//!
//! @seealso
//!   @[File], @[Port], @[Standards.X509]

#include "tls.h"

import ".";
import Constants;

protected void create()
{
  SSL3_DEBUG_MSG("SSL.Context->create\n");

  /* Backwards compatibility */
  multiset(int) blocked = (< CIPHER_rc4 >);
  preferred_suites = get_suites(128, 1, blocked);
}

//! List of supported versions, in order of preference. Defaults to
//! @[PROTOCOL_TLS_1_3] and @[PROTOCOL_TLS_1_2] when elliptic curves are
//! available, otherwise only @[PROTOCOL_TLS_1_2].
//!
//! @note
//!   These defaults apply since Pike 9.1, which introduced TLS 1.3.
//!   Pike 9.0 defaults to @[PROTOCOL_TLS_1_2], @[PROTOCOL_TLS_1_1]
//!   and @[PROTOCOL_TLS_1_0].
//!
//! @note
//!   TLS 1.0 and TLS 1.1 are deprecated (@rfc{8996@}) and excluded
//!   from this default per @rfc{9846@}'s Appendix E -- they are not
//!   removed from the implementation, and a caller may still opt
//!   back into them explicitly (eg via @[configure_suite_b()] or by
//!   setting this field directly) for legacy interop.
array(ProtocolVersion) supported_versions = sizeof(ECC_CURVES) ?
  ({ PROTOCOL_TLS_1_3, PROTOCOL_TLS_1_2 }) : ({ PROTOCOL_TLS_1_2 });

//! Returns a list of possible versions to use, given the version in
//! the client hello header.
array(ProtocolVersion) get_versions(ProtocolVersion client)
{
  // Do we support exactly the version the client advertise?
  int pos = search(supported_versions, client);
  if(pos!=-1) return supported_versions[pos..];

  // Client is TLS 1.2 and we have something later supported? Then we
  // expect supported_versions extension.
  ProtocolVersion high = max(@supported_versions);
  if( client==PROTOCOL_TLS_1_2 && high > PROTOCOL_TLS_1_2 )
    return ({ PROTOCOL_IN_EXTENSION });

  // Return all versions lower than the given client version.
  return filter(supported_versions, lambda(ProtocolVersion v)
    {
      return v<client;
    });
}

//! List of advertised protocols using using TLS application level
//! protocol negotiation.
array(string(8bit))|zero advertised_protocols;

//! Mapping of supported verifier algorithms to hash implementation.
//!
//! @seealso
//!   @[Standards.X509.get_algorithms()]
mapping(Standards.ASN1.Types.Identifier:Crypto.Hash) verifier_algorithms
= filter(Standards.X509.get_algorithms(),
                                     lambda(object o) {
    return !(<
#if constant(Crypto.MD2)
        Crypto.MD2,
#endif
        Crypto.MD5,
        Crypto.SHA1
    >)[o];
});

//! The maximum amount of data that is sent in each SSL packet by
//! @[File]. A value between 1 and @[Constants.PACKET_MAX_SIZE].
int packet_max_size = PACKET_MAX_SIZE;

//! The largest handshake message accepted from the peer, in bytes. A
//! handshake message may be split over several records; one that
//! announces a larger size is refused with an illegal_parameter alert
//! before the rest of it is buffered. The largest messages in practice
//! are Certificate messages with long chains. Defaults to 256 KiB.
int(0..) max_handshake_message_size = 1 << 18;

//! Lists the supported compression algorithms in order of preference.
//!
//! Defaults to @expr{({ COMPRESSION_null })@} due to SSL attacks that
//! target compression.
array(int) preferred_compressors = ({ COMPRESSION_null });

//! If set enable SSL/TLS protocol renegotiation.
//!
//! Defaults to @expr{1@} (enabled).
//!
//! @note
//!   @rfc{7540:9.2.1@} requires this to be turned off after
//!   @[Protocols.HTTP2] communication has started.
int(0..1) enable_renegotiation = 1;

//! If set, the other peer will be probed for the heartbleed bug
//! during handshake. If heartbleed is found the connection is closed
//! with insufficient security fatal error. Requires
//! @expr{Constants.EXTENSION_heartbeat@} to be set in @[extensions].
int(0..1) heartbleed_probe = 0;

//! @decl Alert alert_factory(SSL.Connection con, int level, int description, @
//!			      ProtocolVersion version, @
//!			      string|void message, mixed|void trace)
//!
//! Alert factory.
//!
//! This function may be overloaded to eg obtain logging of
//! generated alerts.
//!
//! @param con
//!   Connection which caused the alert.
//!
//! @param level
//!   Level of alert.
//!
//! @param description
//!   Description code for the alert.
//!
//! @param message
//!   Optional log message for the alert.
//!
//! @note
//!   Not all alerts are fatal, and some (eg @[ALERT_close_notify]) are used
//!   during normal operation.
Alert alert_factory(object con,
		     int(1..2) level, int(8bit) description,
                     ProtocolVersion version, string|void message)
{
  return Alert(level, description, version, message);
}

//! A list of all extensions that will be considered in the handshake
//! process. Extensions not listed will not be sent, and will be
//! ignored if received.
//!
//! The following values are included by default.
//! @int
//!   @value Constants.EXTENSION_renegotiation_info
//!     Protection against renegotiation attack (@rfc{5746@}).
//!   @value Constants.EXTENSION_max_fragment_length
//!     Allows negotiation of the maximum fragment size (@rfc{6066:4@}).
//!   @value Constants.EXTENSION_encrypt_then_mac
//!     Attempts to address attacks against block
//!     ciphers (@rfc{7366@}).
//!   @value Constants.EXTENSION_application_layer_protocol_negotiation
//!     Required to support more than one protocol on the same TLS
//!     port (@rfc{7639@}).
//!   @value Constants.EXTENSION_signature_algorithms
//!     Required to select which out of several certificates to use
//!     (@rfc{5246:7.4.1.4.1@}).
//!   @value Constants.EXTENSION_ec_point_formats
//!     Required for elliptic curve key exchange (@rfc{4492:5.1.2@}).
//!   @value Constants.EXTENSION_elliptic_curves
//!     Required for elliptic curve key exchange (@rfc{4492:5.1.1@}).
//!   @value Constants.EXTENSION_server_name
//!     Allows the client to select which of several domains hosted on
//!     the same server it wants to connect to. Required by many
//!     websites (@rfc{6066:3@}).
//!   @value Constants.EXTENSION_session_ticket
//!     Support session resumption without server-side state
//!     (@rfc{4507@} and @rfc{5077@}).
//!   @value Constants.EXTENSION_next_protocol_negotiation
//!     Not supported by Pike. The server side will just check that
//!     the client packets are correctly formatted.
//!   @value Constants.EXTENSION_signed_certificate_timestamp
//!     Not supported by Pike. The server side will just check that
//!     the client packets are correctly formatted.
//!   @value Constants.EXTENSION_early_data
//!     Needed for TLS 1.3 0-RTT handshake. EXPERIMENTAL.
//!   @value Constants.EXTENSION_padding
//!     This extension is required to avoid a bug in some f5 SSL
//!     terminators for certain sizes of client handshake messages.
//! @endint
//!
//! The following supported values are not included by default.
//! @int
//!   @value Constants.EXTENSION_truncated_hmac
//!     This extension allows for the HMAC to be truncated for a small
//!     win in payload size. Not widely implemented and may be a
//!     security risk (@rfc{6066:7@}).
//!   @value Constants.EXTENSION_heartbeat
//!     This extension allows the client and server to send heartbeats
//!     over the connection. Intended to keep TCP connections
//!     alive. Required to be set to use @[heartbleed_probe]
//!     (@rfc{6520@}).
//!   @value Constants.EXTENSION_extended_master_secret
//!     Binds the master secret to important session parameters to
//!     protect against man in the middle attacks (@rfc{7627@}).
//! @endint
//!
//! @seealso
//!   @rfc{6066@}
multiset(int) extensions = (<
  EXTENSION_renegotiation_info,
  EXTENSION_max_fragment_length,
  EXTENSION_ec_point_formats,
  EXTENSION_encrypt_then_mac,
  EXTENSION_application_layer_protocol_negotiation,
  EXTENSION_signature_algorithms,
  EXTENSION_elliptic_curves,
  EXTENSION_server_name,
  EXTENSION_session_ticket,
  EXTENSION_next_protocol_negotiation,
  EXTENSION_signed_certificate_timestamp,
  EXTENSION_early_data,
  EXTENSION_padding,
  EXTENSION_supported_versions,
  EXTENSION_key_share,
  EXTENSION_psk_key_exchange_modes,
  EXTENSION_pre_shared_key,
>);

//
// --- Cryptography
//

//! Used to generate random cookies for the hello-message. If we use
//! the RSA keyexchange method, and this is a server, this random
//! number generator is not used for generating the master_secret. By
//! default set to @[random_string].
function(int(0..):string(8bit)) random = random_string;

//! Cipher suites we want to support, in order of preference, best
//! first. By default set to all suites with at least 128 bits cipher
//! key length, excluding RC4, and ephemeral and non-ephemeral
//! certificate based key exchange.
array(int)|zero preferred_suites;

//! Supported elliptical curve cipher curves in order of
//! preference. Defaults to all supported curves, ordered with the
//! largest curves first.
array(int) ecc_curves = reverse(sort(indices(ECC_CURVES)));

//! Supported post-quantum key exchange groups, in order of
//! preference. These are hybrids of ML-KEM (FIPS 203) and ECDHE, and
//! are only used in TLS 1.3, where they are preferred over
//! @[ecc_curves]. Defaults to all groups in @[KEM_GROUPS], which is
//! @[GROUP_X25519MLKEM768] with Nettle 4.0 or later.
//!
//! A client offers a key share for the first of them (as a single
//! share, since it's 1216 bytes), and lists the rest in its supported
//! groups. Set it to @expr{({})@} to only use @[ecc_curves].
array(int) kem_groups = indices(KEM_GROUPS);

//! Supported FFDHE groups for DHE key exchanges, in order of preference,
//! most preferred first.
//!
//! Defaults to the full set of supported FFDHE groups from the FFDHE
//! draft, in order of size with the smallest group (2048 bits) first.
//!
//! Server-side the first group in the list that satisfies the NIST guide
//! lines for key strength (NIST SP800-57 5.6.1) (if any) for the selected
//! cipher suite will be selected, and otherwise the largest group.
//!
//! Client-side the list will be reversed (as a precaution if the server
//! actually follows the clients preferences).
array(int) ffdhe_groups = sort(indices(FFDHE_GROUPS));

//! DHE parameter lookup for the FFDHE private range.
//!
//! Add any custom FFDHE-groups here.
//!
//! Defaults to the empty mapping.
//!
//! @note
//!   If you add any groups here, you will also need to update
//!   @[ffdhe_groups] accordingly.
mapping(int(508..511):Crypto.DH.Parameters) private_ffdhe_groups = ([]);

//! The smallest prime, in bits, of a finite field Diffie-Hellman group
//! that a client accepts in a ServerKeyExchange (TLS 1.2 and
//! earlier). A smaller group fails the handshake with a
//! handshake_failure alert, before any computation with it.
//!
//! Defaults to @expr{2048@}, the size of the smallest group in
//! @rfc{7919@}. Old servers may use smaller groups, eg of 1024 bits;
//! to connect to such a server, lower it in the client's context:
//! @code
//!   ctx->min_dh_bits = 1024;
//! @endcode
//! Groups that small are weak; prefer ECDHE suites with such servers
//! if they support them.
//!
//! @seealso
//!   @[max_dh_bits]
int(0..) min_dh_bits = 2048;

//! The largest prime, in bits, of a finite field Diffie-Hellman group
//! that a client accepts in a ServerKeyExchange (TLS 1.2 and
//! earlier). A larger group fails the handshake with a
//! handshake_failure alert, before any computation with it.
//!
//! Defaults to @expr{8192@}, the size of the largest group in
//! @rfc{7919@}.
//!
//! @seealso
//!   @[min_dh_bits], @[max_rsa_bits], @[max_dsa_bits]
int(0..) max_dh_bits = 8192;

//! The largest RSA modulus, in bits, accepted in a certificate from
//! the peer. Certificates are checked when they are received, by
//! clients, and by servers that ask for client certificates. With
//! @[auth_level] @[SSL.Constants.AUTHLEVEL_none] only the peer's own
//! certificate is checked, as the others aren't used. A larger key
//! fails the handshake with an unsupported_certificate alert, before
//! it is used.
//!
//! An RSA key with a modulus larger than 3072 bits must also have a
//! public exponent of at most 64 bits.
//!
//! Defaults to @expr{16384@}.
//!
//! @seealso
//!   @[max_dsa_bits], @[max_dh_bits]
int(0..) max_rsa_bits = 16384;

//! The largest DSA prime, in bits, accepted in a certificate from the
//! peer. Checked as for @[max_rsa_bits].
//!
//! The subgroup order q of a DSA key must also be at most 256 bits,
//! the largest size in FIPS 186-4.
//!
//! Defaults to @expr{8192@}.
//!
//! @seealso
//!   @[max_rsa_bits], @[max_dh_bits]
int(0..) max_dsa_bits = 8192;

//! Check the size of a public key from a certificate sent by the
//! peer against @[max_rsa_bits] and @[max_dsa_bits].
//!
//! @returns
//!   Returns @expr{1@} if the key is acceptable, and @expr{0@} (zero)
//!   if it is too large. Keys of other kinds, eg ECDSA and EdDSA
//!   keys, have sizes fixed by their curves and are acceptable.
int(0..1) peer_key_size_ok(Crypto.Sign.State key)
{
  int bits = key->key_size();
  object k = key;
  if (k->get_e) {
    // RSA. The same limit on the exponent as eg OpenSSL.
    if (bits > max_rsa_bits) return 0;
    object(Gmp.mpz)|zero e = [object(Gmp.mpz)|zero]k->get_e();
    if ((bits > 3072) && e && (e->size() > 64)) return 0;
  } else if (k->get_q) {
    // DSA.
    object(Gmp.mpz)|zero q = [object(Gmp.mpz)|zero]k->get_q();
    // q is 160, 224 or 256 bits in FIPS 186-4, and the cost of
    // verification grows with its size.
    if ((bits > max_dsa_bits) || (q && (q->size() > 256)))
      return 0;
  }
  return 1;
}

//! The set of <hash, signature> combinations to use by us.
//!
//! Only used with TLS 1.2 and later.
//!
//! Defaults to all combinations supported by Pike except for MD5.
//!
//! This list is typically filtered by @[get_signature_algorithms()]
//! to get rid of combinations not supported by the runtime.
//!
//! @note
//!   According to @rfc{5246:7.4.2@} all certificates need to be
//!   signed by any of the supported signature algorithms. To be
//!   forward compatible this list needs to be limited to the
//!   combinations that have existing PKCS identifiers.
//!
//! @seealso
//!   @[get_signature_algorithms()]
array(int) signature_algorithms = ({
#if constant(Crypto.SHA512)
#if constant(Crypto.ECC.Curve)
  SIGNATURE_ecdsa_secp521r1_sha512,
#endif
  // RFC 8446 4.2.3 mandates RSASSA-PSS (never RSASSA-PKCS1-v1_5) for
  // TLS 1.3 CertificateVerify; offer it ahead of the legacy PKCS1
  // variant, which TLS 1.2 and earlier still need.
  SIGNATURE_rsa_pss_sha512,
  SIGNATURE_rsa_pkcs1_sha512,
#endif
#if constant(Crypto.ECC.Curve448)
  SIGNATURE_ed448_intrinsic,
#endif
#if constant(Crypto.SHA384)
#if constant(Crypto.ECC.Curve)
  SIGNATURE_ecdsa_secp384r1_sha384,
#endif
  SIGNATURE_rsa_pss_sha384,
  SIGNATURE_rsa_pkcs1_sha384,
#endif
#if constant(Crypto.ECC.Curve25519)
  SIGNATURE_ed25519_intrinsic,
#endif
#if constant(Crypto.ECC.Curve)
  SIGNATURE_ecdsa_secp256r1_sha256,
#endif
  HASH_sha256 | SIGNATURE_dsa,
  SIGNATURE_rsa_pss_sha256,
  SIGNATURE_rsa_pkcs1_sha256,
#if constant(Crypto.SHA224)
#if constant(Crypto.ECC.Curve)
  HASH_sha224 | SIGNATURE_ecdsa,
#endif
  HASH_sha224 | SIGNATURE_dsa,
#endif
#if constant(Crypto.ECC.Curve)
  HASH_sha1 | SIGNATURE_ecdsa,
#endif
  HASH_sha1 | SIGNATURE_dsa,
  SIGNATURE_rsa_pkcs1_sha1,
});

//! Get the (filtered) set of locally supported signature algorithms.
//!
//! @seealso
//!   @[signature_algorithms]
array(int) get_signature_algorithms(array(int)|void signature_algorithms)
{
  if (!signature_algorithms) {
    signature_algorithms = this_program::signature_algorithms;
  }

#if constant(Crypto.ECC.Curve) && constant(Crypto.SHA512) && \
  constant(Crypto.SHA384) && constant(Crypto.SHA224) && \
  constant(Crypto.ECC.Curve25519) && \
  constant(Crypto.ECC.Curve448)
  return [array(int)]signature_algorithms;
#else
  return [array(int)]
    filter([array(int)]signature_algorithms,
		lambda(SignatureScheme scheme) {
#if !constant(Crypto.ECC.Curve)
		  if ((scheme & SIGNATURE_MASK) == SIGNATURE_ecdsa) return 0;
#endif
		  if ((<
#if constant(Crypto.ECC.Curve25519)
			SIGNATURE_ed25519_intrinsic,
#endif
#if constant(Crypto.ECC.Curve448)
			SIGNATURE_ed448_intrinsic,
#endif
		      >)[scheme]) return 1;
                  // RSASSA-PSS pairs also carry HASH_intrinsic, but (unlike
                  // EdDSA) need their hash availability checked -- PSS_SIG_HASH
                  // already omits unavailable hashes.
                  if (PSS_SIG_HASH[scheme & SIGNATURE_MASK])
                    return !!PSS_SIG_HASH[scheme & SIGNATURE_MASK];
		  if ((<
#if !constant(Crypto.SHA512)
			HASH_sha512,
#endif
#if !constant(Crypto.SHA384)
			HASH_sha384,
#endif
#if !constant(Crypto.SHA224)
			HASH_sha224,
#endif
			HASH_intrinsic,
		      >)[scheme & HASH_MASK]) return 0;
		  return 1;
		});
#endif
}

// Generate a sort key for a cipher suite.
//
// The larger the value, the stronger the cipher suite.
protected int cipher_suite_sort_key(int suite)
{
  array(int) info = [array(int)] (CIPHER_SUITES[suite] || ({ 0, 0, 0 }));

  int keylength = CIPHER_effective_keylengths[info[1]];

  // NB: Currently the hash algorithms are allocated in a suitable order.
  // NB: The hash values are shifted 8 bits.
  int hash = info[2] >> 8;

  // Adjust for the cipher mode.
  if (sizeof(info) > 3) {
    hash |= info[3]<<5;
    if (info[3] == MODE_cbc) {
      // CBC.
      keylength >>= 1;
    }
  } else {
    // Old suite; CBC or RC4.
    // This adjustment is to make some browsers (like eg Chrome)
    // stop complaining, by preferring AES128/GCM to AES256/CBC.
    keylength >>= 1;
  }

  // NB: As are the cipher ids if you disregard the keylengths.
  int cipher = info[1];

  // FIXME: I'm not quite sure about the priorities here.
  int ke_prio = ([
    KE_null:		0,
    KE_dh_anon:		1,
    KE_ecdh_anon:	2,
    KE_fortezza:	3,
    KE_dms:		4,
    KE_rsa_export:	5,
    KE_dh_rsa:		6,
    KE_dh_dss:		7,
    KE_rsa:		8,
    KE_rsa_fips:	9,
    KE_ecdh_rsa:	10,
    KE_ecdh_ecdsa:	11,
    KE_dhe_rsa:		12,
    KE_dhe_dss:		13,
    KE_ecdhe_rsa:	14,
    KE_ecdhe_ecdsa:	15,
  ])[info[0]];

  int auth_prio = keylength && ([
    KE_null:		0,
    KE_dh_anon:		0,
    KE_ecdh_anon:	0,
    KE_fortezza:	1,
    KE_dms:		2,
    KE_rsa_export:	4,	// cf FREAK-attack.
    KE_rsa:		8,
    KE_rsa_fips:	8,
    KE_dhe_rsa:		8,
    KE_ecdhe_rsa:	8,
    KE_dh_dss:		8,
    KE_dh_rsa:		8,
    KE_dhe_dss:		8,
    KE_ecdh_rsa:	8,
    KE_ecdh_ecdsa:	8,
    KE_ecdhe_ecdsa:	8,
  ])[info[0]];

  // int not_anonymous = ke_prio >= 3;

  // Klugde to test GCM.
  // if (sizeof(info) > 3) keylength += 0x100;

  // NB: 8 bits for cipher.
  //     8 bits for hash + mode.
  //     8 bits for key exchange.
  //     12 bits for keylength.
  //     4 bits for auth.
  return cipher | hash << 8 | ke_prio << 16 | keylength << 24 | auth_prio << 36;
}

//! Sort a set of cipher suites according to our preferences.
//!
//! @returns
//!   Returns the array sorted with the most preferrable (aka "best")
//!   cipher suite first.
//!
//! @note
//!   The original array (@[suites]) is modified destructively,
//!   but is not the same array as the result.
array(int) sort_suites(array(int) suites)
{
  sort(map(suites, cipher_suite_sort_key), suites);
  return reverse(suites);
}

//! Get the prioritized list of supported cipher suites
//! that satisfy the requirements.
//!
//! @param min_keylength
//!   Minimum supported effective keylength in bits. Defaults to @expr{128@}.
//!   Specify @expr{-1@} to enable null ciphers.
//!
//! @param ke_mode
//!   Level of protection for the key exchange.
//!   @int
//!     @value 0
//!       Require forward secrecy (ephemeral keys).
//!     @value 1
//!       Also allow certificate based key exchanges.
//!     @value 2
//!       Also allow anonymous server key exchange. Note that this
//!       allows for man in the middle attacks.
//!   @endint
//!
//! @param blacklisted_ciphers
//!   Multiset of ciphers that are NOT to be used. By default RC4, DES
//!   and export ciphers are blacklisted. An empty multiset needs to
//!   be given to unlock these.
//!
//! @param blacklisted_kes
//!   Multiset of key exchange methods that are NOT to be used.
//!
//! @param blacklisted_hashes
//!   Multiset of hash algoriths that are NOT to be used.
//!
//! @param blacklisted_ciphermodes
//!   Multiset of cipher modes that are NOT to be used.
//!
//! @note
//!   The list of suites is also filtered on the current settings of
//!   @[supported_versions].
//!
//! @note
//!   Note that the effective keylength may differ from
//!   the actual keylength for old ciphers where there
//!   are known attacks.
array(int) get_suites(int(-1..)|void min_keylength,
                      int(0..2)|void ke_mode,
		      multiset(int)|void blacklisted_ciphers,
		      multiset(KeyExchangeType)|void blacklisted_kes,
		      multiset(HashAlgorithm)|void blacklisted_hashes,
                      multiset(CipherMode)|void blacklisted_ciphermodes)
{
  if (!min_keylength) min_keylength = 128;	// Reasonable default.

  // Ephemeral key exchange methods.
  multiset(int) kes = (<
    KE_dhe_rsa, KE_dhe_dss,
    KE_ecdhe_rsa, KE_ecdhe_ecdsa,
  >);

  // KE_tls13 is not actually anonymous or static -- TLS 1.3 suites
  // negotiate key exchange via the key_share/pre_shared_key
  // extensions instead of via the suite, so it's not gated behind
  // ke_mode. It's only offered when TLS 1.3 is actually among the
  // supported versions and there are usable key exchange groups, so a
  // context doesn't advertise 1.3-only suite ids it could never select.
  if ((sizeof(ecc_curves) || sizeof(kem_groups)) &&
      has_value(supported_versions, PROTOCOL_TLS_1_3)) {
    kes[KE_tls13] = 1;
  }

  if (ke_mode) {
    // Static certificate based key exchange methods.
    kes |= (<
      KE_rsa, KE_rsa_export, KE_rsa_fips,
      KE_dh_rsa, KE_dh_dss,
#if constant(Crypto.ECC.Curve)
      KE_ecdh_rsa,
      KE_ecdh_ecdsa,
#endif
    >);
    if (ke_mode == 2) {
      // Unsigned key exchange methods.
      kes |= (< KE_null, KE_dh_anon,
#if constant(Crypto.ECC.Curve)
		KE_ecdh_anon,
#endif
      >);
    }
  }

#if constant(Crypto.ECC.Curve)
  if (!sizeof(ecc_curves)) {
    // No ECC curves available ==> No support for ECC.
    kes -= (<
      KE_ecdhe_rsa, KE_ecdhe_ecdsa,
      KE_ecdh_rsa, KE_ecdh_ecdsa,
      KE_ecdh_anon,
    >);
  }
#endif

  if (blacklisted_kes) {
    kes -= [multiset]blacklisted_kes;
  }

  // Filter unsupported key exchange methods.
  array(int) res =
    filter(indices(CIPHER_SUITES),
	   lambda(int suite) {
	     return kes[CIPHER_SUITES[suite][0]];
	   });

  // Filter short effective key lengths.
  if (min_keylength > 0) {
    res = filter(res,
		 lambda(int suite, int min_keylength) {
		   return min_keylength <=
		     CIPHER_effective_keylengths[CIPHER_SUITES[suite][1]];
		 }, min_keylength);
  }

  if( !blacklisted_ciphers )
  {
    // Block export ciphers and DES by default because they are
    // demonstrably broken.
    //
    // Block RC4 because it probably is (RFC 7465).
    //
    // NB: TLS 1.3 prohibits RC4 too, but that's already enforced
    // below (the AEAD-only filter for min(@supported_versions) ==
    // PROTOCOL_TLS_1_3, since no RC4/DES suite is AEAD) without
    // needing to override an *explicit* blacklist here -- doing that
    // unconditionally on max_version alone would silently defeat a
    // caller's explicit attempt to unlock these ciphers (eg an empty
    // multiset, as documented above) the moment PROTOCOL_TLS_1_3 is
    // merely among the supported versions, not necessarily the only
    // one in use.
    blacklisted_ciphers = (< CIPHER_rc4, CIPHER_des, CIPHER_rc4_40,
			      CIPHER_rc2_40, CIPHER_des40 >);
  }
  if( sizeof([multiset]blacklisted_ciphers) )
      res = filter(res,
                   lambda(int suite, multiset(int) blacklisted_hashes) {
                     return !blacklisted_hashes[CIPHER_SUITES[suite][1]];
                   }, blacklisted_ciphers);

#if !constant(Crypto.SHA384)
  // Filter suites needing SHA384 as our Nettle doesn't support it.
  if (!blacklisted_hashes)
    blacklisted_hashes = (< HASH_sha384 >);
  else
    blacklisted_hashes[HASH_sha384] = 1;
#endif
  if (blacklisted_hashes) {
    res = filter(res,
		 lambda(int suite, multiset(int) blacklisted_hashes) {
		   return !blacklisted_hashes[CIPHER_SUITES[suite][2]];
		 }, blacklisted_hashes);
  }

  if (blacklisted_ciphermodes) {
    res = filter(res,
		 lambda(int suite, multiset(int) blacklisted_ciphermodes) {
		   array(int) info = [array(int)]CIPHER_SUITES[suite];
		   int mode = (sizeof(info) > 3)?info[3]:MODE_cbc;
		   return !blacklisted_ciphermodes[mode];
		 }, blacklisted_ciphermodes);
  }

  switch(min(@supported_versions)) {
  case PROTOCOL_TLS_1_3:
    res = filter(res,
		 lambda(int suite) {
		   array(int) info = [array(int)]CIPHER_SUITES[suite];
		   // Non-AEAD suites were obsoleted in TLS 1.3.
		   if (sizeof(info) < 4) return 0;
		   if (info[3] == MODE_cbc) return 0;
		   return 1;
		 });
    break;
  case PROTOCOL_TLS_1_2:
    res = filter(res,
		 lambda(int suite) {
		   array(int) info = [array(int)]CIPHER_SUITES[suite];
		   switch(info[1]) {
		   // Export cipher suites were removed in TLS 1.1.
		   case 0:
		   case CIPHER_rc2_40:
		   case CIPHER_rc4_40:
		   case CIPHER_des40:
		   // IDEA and DES suites were removed in TLS 1.2.
		   case CIPHER_idea:
		   case CIPHER_des:
		     return 0;
		   }
		   return 1;
		 });
    break;
  case PROTOCOL_TLS_1_1:
    res = filter(res,
		 lambda(int suite) {
		   array(int) info = [array(int)]CIPHER_SUITES[suite];
		   // Export cipher suites were removed in TLS 1.1.
		   switch(info[1]) {
		   case 0:
		   case CIPHER_rc2_40:
		   case CIPHER_rc4_40:
		   case CIPHER_des40:
		     return 0;
		   }
		   return 1;
		 });
    break;
  }

  switch(max(@supported_versions)) {
  case PROTOCOL_TLS_1_1:
  case PROTOCOL_TLS_1_0:
  case PROTOCOL_SSL_3_0:
    res = filter(res,
		 lambda(int suite) {
		   array(int) info = [array(int)]CIPHER_SUITES[suite];
		   // AEAD suites are not supported in TLS versions
		   // prior to TLS 1.2.
		   // Hashes other than md5 or sha1 are not supported
		   // prior to TLS 1.2.
		   return (sizeof(info) < 4) && (info[2] <= HASH_sha1);
		 });
    break;
  }
  // Sort and return.
  return sort_suites(res);
}

//! Filter cipher suites from @[preferred_suites] that don't have a
//! key with an effective length of at least @[min_keylength] bits.
void filter_weak_suites(int min_keylength)
{
  if (!preferred_suites || !min_keylength) return;
  preferred_suites =
    filter(preferred_suites,
	   lambda(int suite) {
	     array(int) def = [array(int)]CIPHER_SUITES[suite];
	     return def &&
	       (CIPHER_effective_keylengths[def[1]] >= min_keylength);
	   });
}

#if constant(Crypto.ECC.Curve) && constant(Crypto.AES.GCM) && constant(Crypto.SHA384)

//! Configure the context for Suite B compliant operation.
//!
//! This restricts the context to the cipher suites
//! specified by @rfc{6460@} in strict mode.
//!
//! Additional suites may be enabled, but they will only be
//! selected if a Suite B suite isn't available.
//!
//! @param min_keylength
//!   Minimum supported key length in bits. Either @expr{128@}
//!   or @expr{192@}.
//!
//! @param strictness_level
//!   Allow additional suites.
//!   @int
//!     @value 2..
//!       Strict mode.
//!
//!       Allow only the Suite B suites from @rfc{6460@} and TLS 1.2.
//!     @value 1
//!       Transitional mode.
//!
//!       Also allow the transitional suites from @rfc{5430@} for use
//!       with TLS 1.0 and 1.1.
//!     @value 0
//!       Permissive mode (default).
//!
//!       Also allow other suites that conform to the minimum key length.
//!   @endint
//!
//! @note
//!   This function is only present when Suite B compliant operation
//!   is possible (ie both elliptic curves and GCM are available).
//!
//! @note
//!   Note also that for Suite B server operation compliant certificates
//!   need to be added with @[add_cert()].
//!
//! @seealso
//!   @[get_suites()]
void configure_suite_b(int(128..)|void min_keylength,
		       int(0..)|void strictness_level)
{
  if( !min_keylength ) min_keylength = 256;
  if (min_keylength!=256)
    error("Only keylength 256 supported.\n");

  preferred_suites = ({
    TLS_ecdhe_ecdsa_with_aes_256_gcm_sha384,
  });

  supported_versions = ({ PROTOCOL_TLS_1_2 });

  if (strictness_level < 2) {
    // Transitional or permissive mode.

    // Allow TLS 1.0.
    supported_versions = ({
      PROTOCOL_TLS_1_2,
      PROTOCOL_TLS_1_1,
      PROTOCOL_TLS_1_0,
    });

    // First add the transitional suites.
    preferred_suites += ({
      TLS_ecdhe_ecdsa_with_aes_256_cbc_sha,
    });

    if (strictness_level < 1) {
      // Permissive mode. Add the remaining suites of
      // the required strength.
      preferred_suites += get_suites(min_keylength) - preferred_suites;
    }
  }
}

#endif /* Crypto.ECC.Curve && Crypto.AES.GCM && Crypto.SHA384 */

//! Called by the KeyExchangeExportRSA during KE_rsa_export key
//! exchanges to get the weak RSA key. By default a new 512 bit key is
//! generated for each key exchange. This method can be overloaded to
//! provide caching or alternative means to generate keys.
Crypto.RSA get_export_rsa_key()
{
  return Crypto.RSA()->generate_key(512);
}

// --- PSK API

// In addition to implementing get_psk, get_psk_id if you are a client
// and optionally get_psk_hint if you are a server, the context object
// also needs to ensure the apprioriate PSK cipher suites are in the
// preferred_suites array. If the server is only accepting these PSK
// connections, simply setting the array to a single member is best.
// The client must only include PSK suites when talking to a servers
// known to support it, or risk getting MITM attacks.

//! A context created for server side PSK use can optionally implement
//! get_psk_hint to return a hint string to be sent to the client. If
//! not implemented, or returning 0, no PSK hint will be sent.
optional string(8bit) get_psk_hint();

//! A context created for client side PSK use must implement a
//! get_psk_id method, which will be called with the server provided
//! hint, or 0 if no hint was sent. Note that while there is an API
//! difference between no hint and a zero length hint, some PSK modes
//! are unable to send no hints.
//!
//! The method should return a key id
//! for the PSK, which will be sent to the server. If the hint is not
//! valid, 0 should be returned.
optional string(8bit) get_psk_id(string(8bit) hint);

//! A context created for PSK use must implement a get_psk method,
//! which will be called with the key id, and should return the key to
//! be used for the connection. If the id is not valid, 0 should be
//! returned.
optional string(8bit) get_psk(string(8bit) id);

//
// --- Certificates and authentication
//

// Unless connecting in anonymous mode the server has to have a set of
// CertificatePair certificate chains to sign its handshake with.
// These are stored in the cert_chains_domain mapping, where they are
// retrieved based on domain the client is connecting to.
//
// If the server sends a certificate request the client has to respond
// with a certificate matching the requested issuer der. These are
// stored in the cert_chains_issuer mapping.
//
// FIXME: Currently only one client certificate per der issuer is
// supported. If multiple are added a random one will be selected,
// which later may fail when verified against supported certificate
// types, hash/signature algorithms.
//
// FIXME: There is no need to allow the same context object to be used
// both for client and server side, so we could join
// cert_chains_domain and cert_chains_issuer into one system.
//
// The client/server potentially has a set of trusted issuers
// certificates (root certificates) that are used to validate the
// server/client sent certificate. These are stored in trusted_issuers
// and in a cache from subject der to Verifier object. FIXME: Should
// use key identifier.

//! Policy for client authentication. One of
//! @[SSL.Constants.AUTHLEVEL_none],
//! @[SSL.Constants.AUTHLEVEL_verify], @[SSL.Constants.AUTHLEVEL_ask]
//! and @[SSL.Constants.AUTHLEVEL_require].
//!
//! In a client this is the policy for the server's certificate.
//! @[SSL.Constants.AUTHLEVEL_require] checks that the certificate
//! chain leads to one of the trusted issuers
//! (@[set_trusted_issuers()]). @[SSL.Constants.AUTHLEVEL_verify]
//! checks it too when trusted issuers are set, but without them it
//! accepts any chain that ends in a self-signed certificate, and so
//! does not authenticate the server.
//!
//! Defaults to SSL.Constants.AUTHLEVEL_none.
//!
//! @note
//!   In TLS 1.3, a client certificate is only requested during the
//!   handshake (post-handshake authentication isn't supported), and
//!   a resumed session keeps the client certificate of the session
//!   that issued its ticket. It is only resumed while that
//!   certificate is still accepted.
int auth_level = AUTHLEVEL_none;

//! Array of authorities that are accepted for client certificates.
//! The server will only accept connections from clients whose
//! certificate is signed by one of these authorities. The string is a
//! DER-encoded certificate, which typically must be decoded using
//! @[MIME.decode_base64] or @[Standards.PEM.Messages] first.
//!
//! Note that it is presumed that the issuer will also be trusted by
//! the server. See @[trusted_issuers] for details on specifying
//! trusted issuers.
//!
//! If empty, the server will accept any client certificate whose
//! issuer is trusted by the server.
void set_authorities(array(string) a)
{
  authorities = a;
  update_authorities();
}

//! Get the list of allowed authorities. See @[set_authorities].
array(string) get_authorities()
{
  return authorities;
}

protected array(string) authorities = ({});
array(string(8bit)) authorities_cache = ({});

//! Sets the list of trusted certificate issuers.
//!
//! @param issuers
//!
//! An array of certificate chains whose root is self signed (ie a
//! root issuer), and whose final certificate is an issuer that we
//! trust. The root of the certificate should be first certificate in
//! the chain. The string is a DER-encoded certificate, which
//! typically must be decoded using @[MIME.decode_base64] or
//! @[Standards.PEM.Messages] first.
//!
//! If this array is left empty, and the context is set to verify
//! certificates, a certificate chain must have a root that is self
//! signed.
//!
//! @note
//!   A session made before a change is only resumed if the peer
//!   certificate stored in it is still accepted.
void set_trusted_issuers(array(array(string(8bit))) issuers)
{
  trusted_issuers = issuers;
  update_trusted_issuers();
}

//! Get the list of trusted issuers. See @[set_trusted_issuers].
array(array(string(8bit))) get_trusted_issuers()
{
  return trusted_issuers;
}

//! The set of trusted certificate issuers.
//!
//! This is set by @[set_trusted_issuers()] and retrieved
//! by @[get_trusted_issuers()].
protected array(array(string(8bit))) trusted_issuers = ({});

//! Mapping from DER-encoded issuer to @[Standards.X509.Verifier]s
//! compatible with eg @[Standards.X509.verify_certificate()] and
//! @[Standards.X509.load_authorities()].
//!
//! @seealso
//!   @[get_trusted_issuers()], @[set_trusted_issuers()]
mapping(string(8bit):array(Standards.X509.Verifier)) trusted_issuers_cache = ([]);

//! The possible client authentication methods. Used only if
//! auth_level is AUTH_ask or AUTH_require. Generated by
//! @[set_authorities].
array(int) client_auth_methods = ({});

// Lookup from issuer DER to an array of suitable @[CertificatePair]s,
// sorted in order of strength.
protected mapping(string(8bit):array(CertificatePair)) cert_chains_issuer = ([]);

// Lookup from DN/SNI domain name/glob to an array of suitable
// @[CertificatePair]s, sorted in order of strength.
protected mapping(string(8bit):array(CertificatePair)) cert_chains_domain = ([]);

//! Look up a suitable set of certificates for the specified issuer.
//! @[UNDEFINED] if no certificate was found. Called only by the
//! ClientConnection as a response to a certificate request.
array(CertificatePair)|zero find_cert_issuer(array(string) ders)
{
  // Return the first matching issuer. FIXME: Should we merge if
  // several matching issuers are found?
  foreach(ders, string der)
    if(cert_chains_issuer[der])
      return cert_chains_issuer[der];

  // We MAY return any certificate here. Let's not reveal any
  // certificates not specifically requested.
  return UNDEFINED;
}

//! Look up a suitable set of certificates for the specified domain.
//! @[UNDEFINED] if no certificate was found. Called only by the
//! Server.
array(CertificatePair)|zero find_cert_domain(string(8bit) domain)
{
  if( domain )
  {
    if( cert_chains_domain[domain] )
      return cert_chains_domain[domain];

    // Return first matching chain that isn't a fallback certificate.
    foreach(cert_chains_domain; string g; array(CertificatePair) chains)
      if( (g != "*") && glob(g, domain) )
        return chains;
  }

  return cert_chains_domain["*"];
}

//! Returns a list of all server certificates added with @[add_cert].
array(CertificatePair) get_certificates()
{
  mapping(CertificatePair:int) c = ([]);
  foreach(cert_chains_domain;; array(CertificatePair) chains)
    foreach(chains, CertificatePair p)
      c[p]++;
  return indices(c);
}

//! Add a certificate.
//!
//! This function is used on both servers and clients to add
//! a key and chain of certificates to the set of certificate
//! candidates to use in @[find_cert_domain()] and @[find_cert_issuer()].
//!
//! On a server these are used in the normal initial handshake,
//! while on a client they are only used if a server requests
//! client certificate authentication.
//!
//! @param key
//!   Private key matching the first certificate in @[certs].
//!
//!   Supported key types are currently:
//!   @mixed
//!     @type Crypto.RSA.State
//!       Rivest-Shamir-Adelman.
//!     @type Crypto.DSA.State
//!       Digital Signing Algorithm.
//!     @type Crypto.ECC.Curve.ECDSA
//!       Elliptic Curve Digital Signing Algorithm.
//!   @endmixed
//!
//!   This key MUST match the public key in the first certificate
//!   in @[certs].
//!
//! @param certs
//!   A chain of X509.v1 or X509.v3 certificates, with the local
//!   certificate first and root-most certificate last.
//!
//! @param extra_name_globs
//!   Further SNI globs (than the ones in the first certificate), that
//!   this certificate should be selected for. Typically used to set
//!   the default certificate(s) by specifying @expr{({ "*" })@}.
//!
//!   The SNI globs are only relevant for server-side certificates.
//!
//! @param cp
//!   An alternative is to send an initialized @[CertificatePair].
//!
//! @throws
//!   The function performs various validations of the @[key]
//!   and @[certs], and throws errors if the validation fails.
//!
//! @seealso
//!   @[find_cert_domain()], @[find_cert_issuer()].
void add_cert(Crypto.Sign.State key, array(string(8bit)) certs,
	      array(string(8bit))|void extra_name_globs)
{
  CertificatePair cp = CertificatePair(key, certs, extra_name_globs);
  add_cert(cp);
}
variant void add_cert(string(8bit) key, array(string(8bit)) certs,
                      array(string(8bit))|void extra_name_globs)
{
  object(Crypto.Sign.State)|zero _key =
    Standards.PKCS.RSA.parse_private_key(key) ||
    Standards.PKCS.DSA.parse_private_key(key) ||
    Standards.PKCS.parse_private_key(key) ||
#if constant(Crypto.ECC.Curve)
    Standards.PKCS.ECDSA.parse_private_key(key) ||
#endif
    0;
  if (!_key) {
    key = "CENSORED";
    error("Failed to parse private key.\n");
  }
  add_cert([object]_key, certs, extra_name_globs);
}
variant void add_cert(CertificatePair cp)
{
  void add(string what, mapping(string:array(CertificatePair)) to)
  {
    if( !to[what] )
      to[what] = ({cp});
    else
      to[what] = sort( to[what]+({cp}) );
  };

  // FIXME: Look at leaf flags to determine which mapping to store the
  // chains in.

  // Insert cp in cert_chains both under all DN/SNI names/globs and
  // under issuer DER. Keep lists sorted by strength.
  foreach( [array(string(8bit))] cp->globs, string(8bit) id )
    add(id, cert_chains_domain);

  add(cp->issuers[0], cert_chains_issuer);
}

// update the cached decoded authorities list
private void update_authorities()
{
  authorities_cache = ({});
  mapping(int:int) cert_types = ([]);
  foreach(authorities, string a)
  {
    Standards.X509.TBSCertificate tbs = [object(Standards.X509.TBSCertificate)]
                                        Standards.X509.decode_certificate(a);
    Standards.ASN1.Types.Identifier id
                                    = [object(Standards.ASN1.Types.Identifier)]
                                      tbs->algorithm[0];

    // --- START Duplicated code from CertificatePair
    SignatureScheme sign_alg =
      [object(SignatureScheme)]pkcs_der_to_sign_alg[id->get_der()];
    if (!sign_alg) error("Unknown signature algorithm.\n");

    int cert_type = ([
      SIGNATURE_rsa: AUTH_rsa_sign,
      SIGNATURE_dsa: AUTH_dss_sign,
      SIGNATURE_ecdsa: AUTH_ecdsa_sign,
    ])[sign_alg & SIGNATURE_MASK];
    // --- END Duplicated code from CertificatePair

    cert_types[cert_type]++;
    authorities_cache += ({ tbs->subject->get_der() });
  }
  client_auth_methods = indices(cert_types);
}

// update the cached decoded issuers list
private void update_trusted_issuers()
{
  trusted_issuers_cache=([]);
  foreach(trusted_issuers, array(string) i)
  {
    // make sure the chain is valid and intact.
    mapping result
     = [mapping] Standards.X509.verify_certificate_chain(i, ([]), 0);

    if(!result->verified)
      error("Broken trusted issuer chain!\n");

    // FIXME: The pathLenConstraint does not survive the cache.

    // The leaf of the trusted issuer is the root to validate
    // certificate chains against.
    Standards.X509.TBSCertificate cert =
      ([array(object(Standards.X509.TBSCertificate))]result->certificates)[-1];

    if( !cert->ext_basicConstraints_cA ||
        !(cert->ext_keyUsage & Standards.X509.KU_keyCertSign) )
      error("Trusted issuer not allowed to sign other certificates.\n");

    trusted_issuers_cache[cert->subject->get_der()] += ({ cert->public_key });
  }
}


//
// --- Sessions
//

//! Non-zero to enable caching of sessions
int use_cache = 1;

//! Sessions are removed from the cache when they have been inactive
//! more than this number of seconds. Sessions are also removed from
//! the cache if a connection using the session dies unexpectedly.
int session_lifetime = 600;

//! Maximum number of sessions to keep in the cache.
int max_sessions = 1000;

//! TLS 1.3 (@rfc{8446:4.2.10@}/@rfc{8446:8@}): non-zero to accept
//! 0-RTT early data -- both on tickets we issue (advertised via
//! @expr{max_early_data_size@} below) and at handshake time when a
//! client offers it. Off by default: accepting 0-RTT is a real
//! anti-replay responsibility (this implementation mitigates it via
//! single-use tickets, see @[ServerConnection.reply_new_session_1_3()])
//! that shouldn't be silently opted into.
//!
//! @seealso
//!   @[max_early_data_size]
//!
//! @note
//!   Available since Pike 9.1.
int(0..1) accept_early_data = 0;

//! TLS 1.3 (@rfc{8446:4.6.1@}): maximum amount of 0-RTT application
//! data this context is willing to accept per connection. @expr{0@}
//! disables 0-RTT entirely regardless of @[accept_early_data] (no
//! ticket we issue ever advertises @expr{max_early_data_size@}, and
//! any @expr{early_data@} a client offers anyway is rejected).
//!
//! @note
//!   Available since Pike 9.1.
int max_early_data_size = 0;

//! TLS 1.3 (@rfc{8446:4.2.10@}): tolerance, in seconds, for the
//! ticket-age freshness check gating 0-RTT acceptance specifically
//! (ordinary, non-0-RTT PSK resumption is unaffected by this). The
//! RFC deliberately leaves the exact tolerance unspecified ("a small
//! tolerance, say, 10 seconds").
//!
//! @note
//!   Available since Pike 9.1.
int early_data_ticket_age_tolerance = 10;

//! Cached sessions indexed by their session identifiers or tickets.
mapping(string:Session) session_cache = ([]);

// Remove sessions older than @[session_lifetime] from the session cache.
void forget_old_sessions()
{
  int t = time() - session_lifetime;
  foreach(session_cache; string id; Session session)
  {
    if(session->last_activity < t)
    {
      SSL3_DEBUG_MSG("SSL.Context->forget_old_sessions: "
                     "garbing session %s due to session_lifetime limit\n",
                     String.string2hex(id));
      m_delete (session_cache, id);
    }
  }
}

//! Lookup a session identifier in the cache. Returns the
//! corresponding session, or zero if it is not found or caching is
//! disabled.
object(Session)|zero lookup_session(string id)
{
  object(Session)|zero res = use_cache && session_cache[id];
  if (!res && use_cache) {
    SSL3_DEBUG_MSG("%O: Failed to lookup session %s.\n"
                   "%O: Sessions in cache: %O\n",
                   this_function, String.string2hex(id),
                   this_function,
                   map(indices(session_cache), String.string2hex));
  }
  return res;
}

//! Decode a session ticket and return the corresponding session
//! if valid or zero if invalid.
//!
//! @note
//!   The default implementation just calls @[lookup_session()].
//!
//!   Override this function (and @[encode_ticket()]) to implement
//!   server-side state-less session resumption.
//!
//! @seealso
//!   @[encode_ticket()], @[lookup_session()]
object(Session)|zero decode_ticket(string(8bit) ticket)
{
  return lookup_session(ticket);
}

//! Generate a session ticket for a session.
//!
//! @note
//!   The default implementation just generates a random ticket
//!   and calls @[record_session()] to store it.
//!
//!   Over-ride this function (and @[decode_ticket()]) to implement
//!   server-side state-less session resumption.
//!
//! @returns
//!   @array
//!     @elem string(8bit) 0
//!       Non-empty string with the ticket.
//!     @elem int 1
//!       Lifetime hint for the ticket.
//!   @endarray
//!
//! @note
//!   If the context signals that it does offer tickets via
//!   @[offers_tickets()], this function @b{must@} offer an encoded ticket
//!   for the session as the connection may have signalled to the client
//!   that a ticket @b{will be@} offered. However, tickets are not guaranteed
//!   to be actually usable, so if you cannot offer a ticket when you must,
//!   @expr{"INVALID"@} might be an option...
//!
//! @seealso
//!   @[decode_ticket()], @[record_session()], @rfc{4507:3.3@}
array(string(8bit)|int)|zero encode_ticket(Session session)
{
  if (!use_cache) return 0;
  // Always generate a fresh ticket for new sessions. encode_ticket() is
  // only called for new (non-resumed) sessions; the resumption path
  // re-sends the existing ticket directly. Reusing session->ticket here
  // would incorrectly reuse a ticket the client presented from a previous
  // server run (e.g. after a restart), causing other concurrent connections
  // presenting the same old ticket to find this new session in the cache
  // and attempt resumption with a mismatched master secret.
  string(8bit)|zero ticket;
  do {
    ticket = random(32);
  } while(session_cache[ticket]);
  session->ticket = ticket;
  session->ticket_expiry_time = time(1) + 3600;
  string(8bit)|zero orig_id = session->identity;
  session->identity = ticket;
  record_session(session);
  session->identity = orig_id;
  return ({ ticket, 3600 });
}

//! TLS 1.3 (@rfc{8446:4.6.1@}) analogue of @[encode_ticket()]: issue a
//! ticket carrying a resumption PSK, rather than TLS 1.0-1.2's
//! master_secret-based ticket. Reuses the same @[session_cache]
//! storage and keying (by ticket bytes) as @[encode_ticket()] --
//! @[decode_ticket()]'s default implementation (a plain
//! @[lookup_session()]) works unchanged for either kind of ticket;
//! the two are told apart by whether @expr{Session()->tls13_psk@} is
//! set.
//!
//! @param session
//!   The just-completed TLS 1.3 connection's session. Its
//!   @[Session.identity] is temporarily repointed at the new ticket
//!   for caching purposes, exactly as @[encode_ticket()] does, then
//!   restored.
//!
//! @param psk
//!   The resumption PSK, derived by the caller from this connection's
//!   @expr{key_schedule->resumption_master_secret@} and a per-ticket
//!   nonce (@rfc{8446:4.6.1@}).
//!
//! @note
//!   The caller is responsible for setting @expr{session->
//!   tls13_alpn_protocol@} (from the connection's negotiated
//!   @expr{application_protocol@}, if any) before calling this --
//!   that's connection-level state this @[Context] method has no
//!   access to. @[max_early_data_size] (below) is policy this
//!   @[Context] does own, so it's applied here directly.
//!
//! @returns
//!   @array
//!     @elem string(8bit) 0
//!       The opaque ticket, or @expr{0@} (zero) if tickets aren't
//!       offered.
//!     @elem int 1
//!       Ticket lifetime in seconds.
//!     @elem int 2
//!       The ticket_age_add obfuscation value (@rfc{8446:4.2.11@}).
//!   @endarray
//!
//! @seealso
//!   @[encode_ticket()], @[decode_ticket()]
array(string(8bit)|int)|zero encode_ticket_1_3(Session session,
                                              string(8bit) psk)
{
  if (!use_cache) return 0;
  string(8bit)|zero ticket;
  do {
    ticket = random(32);
  } while(session_cache[ticket]);

  int ticket_age_add;
  sscanf(random(4), "%4c", ticket_age_add);

  session->ticket = ticket;
  session->ticket_expiry_time = time(1) + 3600;
  session->tls13_psk = psk;
  session->tls13_ticket_age_add = ticket_age_add;
  session->tls13_ticket_issue_time = time(1);
  session->tls13_max_early_data_size =
    (accept_early_data && (max_early_data_size > 0)) ? max_early_data_size : 0;
  string(8bit)|zero orig_id = session->identity;
  session->identity = ticket;
  record_session(session);
  session->identity = orig_id;
  return ({ ticket, 3600, ticket_age_add });
}

//! Signals if the context @b{will@} offer a session ticket via
//! @[encode_ticket()].
//!
//! @note
//!   If @[encode_ticket()] is overridden to return @expr{0@}, this method
//!   must also be overridden to return @expr{0@}, otherwise the server will
//!   advertise session ticket support to clients but never issue a ticket.
int(0..1) offers_tickets()
{
    return !!use_cache;
}

//! Create a new session.
Session new_session()
{
  string(8bit) id = "";
  if(use_cache)
    do {
      id = random(32);
    } while( session_cache[id] );

  Session s = Session(id);
  s->ffdhe_groups = ffdhe_groups;

  return s;
}

//! Add a session to the cache (if caching is enabled).
void record_session(Session s)
{
  if (use_cache && sizeof(s->identity||""))
  {
    if( sizeof(session_cache) > max_sessions )
    {
      forget_old_sessions();
      int to_delete = sizeof(session_cache)-max_sessions;
      foreach(session_cache; string id;)
      {
        // Randomly delete sessions to keep within the limit.
        if( to_delete-- < 0 ) break;
        SSL3_DEBUG_MSG("SSL.Context->record_session: "
                       "garbing session %O due to max_sessions limit\n",
                       String.string2hex(id));
        m_delete (session_cache, id);
      }
    }
    SSL3_DEBUG_MSG("SSL.Context->record_session: caching session %O\n",
                   String.string2hex(s->identity));
    session_cache[s->identity] = s;
  }
}

//! Invalidate a session for resumption and remove it from the cache.
void purge_session(Session s)
{
  SSL3_DEBUG_MSG("SSL.Context->purge_session: %O\n",
                 String.string2hex(s->identity || ""));
  if (s->identity)
    m_delete (session_cache, s->identity);
  // Ticket sessions store the cache entry under the ticket key, not under
  // identity (which is set to "" during the abbreviated handshake path).
  // Remove the ticket entry separately to avoid ghost entries.
  if (s->ticket)
    m_delete (session_cache, s->ticket);
  /* RFC 4346 7.2:
   *   In this case [fatal alert], other connections corresponding to
   *   the session may continue, but the session identifier MUST be
   *   invalidated, preventing the failed session from being used to
   *   establish new connections.
   */
  s->identity = 0;
  if (s->version > PROTOCOL_TLS_1_2) {
    // In TLS 1.2 and earlier the master_secret may be shared
    // between multiple concurrent connections (cf eg above),
    // so we can't scratch the master secret.
    s->master_secret = 0;
  }
}


//
// --- Compatibility code
//

//! @decl int verify_certificates
//!
//! Determines whether certificates presented by the peer are
//! verified, or just accepted as being valid.
//!
//! @deprecated auth_level

__deprecated__ void `verify_certificates=(int i)
{
  if(!i)
    auth_level = AUTHLEVEL_none;
  else if(auth_level < AUTHLEVEL_verify)
    auth_level = AUTHLEVEL_verify;
}

__deprecated__ int `verify_certificates()
{
  return auth_level >= AUTHLEVEL_verify;
}

//! @decl int require_trust
//!
//! When set, require the chain to be known, even if the root is self
//! signed.
//!
//! Note that if set, and certificates are set to be verified, trusted
//! issuers must be provided, or no connections will be accepted.
//!
//! @deprecated auth_level

__deprecated__ void `require_trust=(int i)
{
  if(i)
    auth_level = AUTHLEVEL_require;
  else if(auth_level > AUTHLEVEL_verify)
    auth_level = AUTHLEVEL_verify;
}

__deprecated__ int `require_trust()
{
  return auth_level >= AUTHLEVEL_require;
}

//! @decl int(0..1) encrypt_then_mac
//!
//! Attempt to enable encrypt-then-mac mode. Defaults to @expr{1@}.
//!
//! @deprecated extensions

__deprecated__ void `encrypt_then_mac=(int(0..1) i)
{
  extensions[EXTENSION_encrypt_then_mac] = !!i;
}

__deprecated__ int(0..1) `encrypt_then_mac()
{
  return !!extensions[EXTENSION_encrypt_then_mac];
}

//! @decl int min_version
//! @decl int max_version
//!
//! The accepted range of versions for the client/server. List
//! specific versions in @[supported_versions] instead.
//!
//! @deprecated supported_versions

ProtocolVersion `min_version()
{
  return min(@supported_versions);
}

ProtocolVersion `max_version()
{
  return max(@supported_versions);
}

protected void generate_versions(ProtocolVersion min, ProtocolVersion max)
{
  supported_versions = [array(int(16bit))]reverse(enumerate([int(16bit)](max-min+1), 1, min));
}

void `min_version=(ProtocolVersion version)
{
  ProtocolVersion m = max_version;
  if( version > m )
    supported_versions = ({ version });
  else
    generate_versions(version, m);
}

void `max_version=(ProtocolVersion version)
{
  ProtocolVersion m = min_version;
  if( version < m )
    supported_versions = ({ version });
  else
    generate_versions(m, version);
}
