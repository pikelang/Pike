//!
//! Public-Key Cryptography Standards (PKCS).
//!
//! This is the Pike API for dealing with a set of standards
//! initially published by RSA Security Inc, and later by IETF
//! and others in various RFCs.
//!
//! @seealso
//!   @[Standards.ASN1], @[Crypto],
//!   @rfc{2314@}, @rfc{2459@}, @rfc{2986@}, @rfc{3279@}, @rfc{3280@},
//!   @rfc{4055@}, @rfc{4985@}, @rfc{5208@}, @rfc{5280@}, @rfc{5480@},
//!   @rfc{5639@}, @rfc{5915@}, @rfc{5958@}, @rfc{7292@}, @rfc{7468@}

#pike __REAL_VERSION__

import Standards.ASN1.Types;

private object RSA;
private object DSA;
#if constant(Nettle.ECC_Curve)
private object ECDSA;
#endif /* Nettle.ECC_Curve */

// The DSA parameters p, q and g of an algorithm identifier.
private array(Gmp.mpz)|zero dsa_parameters(Sequence alg)
{
  if ((sizeof(alg->elements) != 2) ||
      (alg->elements[1]->type_name != "SEQUENCE") ||
      (sizeof(alg->elements[1]->elements) != 3) ||
      sizeof(alg->elements[1]->elements->type_name - ({ "INTEGER" })))
    return 0;
  return map(alg->elements[1]->elements->value, Gmp.mpz);
}

#if constant(Nettle.Curve25519)
// The EdDSA curve (a Crypto.ECC.Curve) of an algorithm identifier
// (RFC 8410:3), which has no parameters.
//
// NB: Crypto is resolved at runtime, since it uses this module.
private object|zero eddsa_curve(Sequence alg)
{
  if (sizeof(alg->elements) != 1) return 0;
  foreach(({ "Crypto.ECC.Curve25519", "Crypto.ECC.Curve448" }), string name) {
    object|zero c = master()->resolv(name);
    if (c && (c->pkcs_eddsa_id() == alg->elements[0])) return c;
  }
  return 0;
}
#endif

//! Parse a PKCS#10 SubjectPublicKeyInfo (cf @rfc{5280:4.1@} and @rfc{7468:13@}).
//!
//! @seealso
//!   @[parse_private_key()], @[RSA.parse_public_key()], @[DSA.parse_public_key()]
Crypto.Sign.State parse_public_key(Sequence seq)
{
  if ((sizeof(seq->elements) != 2) ||
      (seq->elements[0]->type_name != "SEQUENCE") ||
      (seq->elements[1]->type_name != "BIT STRING") ||
      !sizeof(seq->elements[0]->elements) ||
      (sizeof(seq->elements[0]->elements) > 2) ||
      (seq->elements[0]->elements[0]->type_name != "OBJECT IDENTIFIER"))
    return UNDEFINED;

  // FIXME: Care about the attribute set (element 4)?
  Identifier alg_id = seq->elements[0]->elements[0];
  if (alg_id == .Identifiers.rsa_id) {
    if(!RSA)
      RSA = master()->resolv("Standards.PKCS.RSA");
    return RSA->parse_public_key(seq->elements[1]->value);
  }
  if (alg_id == .Identifiers.dsa_id) {
    if(!DSA)
      DSA = master()->resolv("Standards.PKCS.DSA");
    array(Gmp.mpz)|zero params = dsa_parameters(seq->elements[0]);
    if (!params) return UNDEFINED;
    return DSA->parse_public_key(seq->elements[1]->value, @params);
  }
#if constant(Nettle.Curve25519)
  // RFC 8410:4.
  object|zero curve = eddsa_curve(seq->elements[0]);
  if (curve) {
    if (catch {
        return curve->EdDSA()->set_public_key(seq->elements[1]->value);
      })
      return UNDEFINED;
  }
#endif
#if constant(Nettle.ECC_Curve)
  // RFC 5915:1a.
  if ((alg_id == .Identifiers.ec_id) ||
      (alg_id == .Identifiers.ec_dh_id) ||
      (alg_id == .Identifiers.ec_mqw_id)) {
    // The curve parameters are required (RFC 5480:2.1.1).
    if (sizeof(seq->elements[0]->elements) != 2) return UNDEFINED;
    if(!ECDSA)
      ECDSA = master()->resolv("Standards.PKCS.ECDSA");
    Crypto.ECC.Curve curve =
      ECDSA->parse_ec_parameters(seq->elements[0]->elements[1]);
    if (!curve) return UNDEFINED;
    return ECDSA->parse_public_key(seq->elements[1]->value, curve);
  }
#endif /* Nettle.ECC_Curve */
  return UNDEFINED;
}

//!
variant Crypto.Sign.State parse_public_key(string key)
{
  Object a = Standards.ASN1.Decode.simple_der_decode(key);

  if (!a || (a->type_name != "SEQUENCE"))
    return UNDEFINED;
  return parse_public_key([object(Sequence)]a);
}

//! Parse a PKCS#8 PrivateKeyInfo (cf @rfc{5208:5@}), or a
//! OneAsymmetricKey (cf @rfc{5958:2@}), whose public key is ignored.
//!
//! @seealso
//!   @[parse_public_key()], @[RSA.parse_private_key()], @[DSA.parse_private_key()]
Crypto.Sign.State parse_private_key(Sequence seq)
{
  if ((sizeof(seq->elements) < 3) ||
      (sizeof(seq->elements) > 5) ||
      (seq->elements[1]->type_name != "SEQUENCE") ||
      (seq->elements[2]->type_name != "OCTET STRING") ||
      (seq->elements[0]->type_name != "INTEGER") ||
      // Version 0, or 1 with a public key (RFC 5958:2).
      (seq->elements[0]->value < 0) || (seq->elements[0]->value > 1) ||
      !sizeof(seq->elements[1]->elements) ||
      (sizeof(seq->elements[1]->elements) > 2) ||
      (seq->elements[1]->elements[0]->type_name != "OBJECT IDENTIFIER"))
    return UNDEFINED;
  // The optional attributes [0] and public key [1].
  foreach(seq->elements[3..], Object o) {
    if (o->get_cls() != 2) return UNDEFINED;
  }

  // FIXME: Care about the attributes?
  Identifier alg_id = seq->elements[1]->elements[0];
  if (alg_id == .Identifiers.rsa_id) {
    if(!RSA)
      RSA = master()->resolv("Standards.PKCS.RSA");
    return RSA->parse_private_key(seq->elements[2]->value);
  }
  if (alg_id == .Identifiers.dsa_id) {
    if(!DSA)
      DSA = master()->resolv("Standards.PKCS.DSA");
    array(Gmp.mpz)|zero params = dsa_parameters(seq->elements[1]);
    if (!params) return UNDEFINED;
    return DSA->parse_pkcs8_private_key(seq->elements[2]->value, @params);
  }
#if constant(Nettle.Curve25519)
  // RFC 8410:7: The private key is an OCTET STRING in the OCTET STRING.
  object|zero curve = eddsa_curve(seq->elements[1]);
  if (curve) {
    Object key =
      Standards.ASN1.Decode.simple_der_decode(seq->elements[2]->value);
    if (!key || (key->type_name != "OCTET STRING")) return UNDEFINED;
    object eddsa = curve->EdDSA();
    if (catch { eddsa->set_private_key(key->value); }) return UNDEFINED;
    return eddsa;
  }
#endif
#if constant(Nettle.ECC_Curve)
  // RFC 5915:1a.
  if ((alg_id == .Identifiers.ec_id) ||
      (alg_id == .Identifiers.ec_dh_id) ||
      (alg_id == .Identifiers.ec_mqw_id)) {
    // The curve parameters are required (RFC 5480:2.1.1).
    if (sizeof(seq->elements[1]->elements) != 2) return UNDEFINED;
    if(!ECDSA)
      ECDSA = master()->resolv("Standards.PKCS.ECDSA");
    Crypto.ECC.Curve curve =
      ECDSA->parse_ec_parameters(seq->elements[1]->elements[1]);
    return ECDSA->parse_private_key(seq->elements[2]->value, curve);
  }
#endif /* Nettle.ECC_Curve */
  return UNDEFINED;
}

//!
variant Crypto.Sign.State parse_private_key(string key)
{
  Object a = Standards.ASN1.Decode.simple_der_decode(key);

  if (!a || (a->type_name != "SEQUENCE"))
    return UNDEFINED;
  return parse_private_key([object(Sequence)]a);
}

