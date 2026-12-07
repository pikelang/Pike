//! EdDSA key operations, as specified in @rfc{8410@}.
//!
//! The functions take the EdDSA objects of @[Crypto.ECC.Curve25519]
//! and @[Crypto.ECC.Curve448].
//!
//! @seealso
//!   @[Standards.PKCS.parse_private_key()] and
//!   @[Standards.PKCS.parse_public_key()] to read the keys.

#pike __REAL_VERSION__
#pragma strict_types
#require constant(Crypto.ECC.Curve25519)

import Standards.ASN1.Types;

// Throws an error if eddsa isn't an EdDSA key.
protected void check_eddsa(Crypto.Sign.State eddsa)
{
  Object id = eddsa->pkcs_algorithm_identifier()->elements[0];
  if ((id != .Identifiers.eddsa25519_id) && (id != .Identifiers.eddsa448_id))
    error("Not an EdDSA key: %O.\n", eddsa);
}

//! Create a DER-coded CurvePrivateKey structure (@rfc{8410:7@}): the
//! private key in an OCTET STRING.
string(8bit) private_key(Crypto.Sign.State eddsa)
{
  check_eddsa(eddsa);
  // NB: Crypto.Sign.State has no get_private_key().
  object key = [object]((mixed)eddsa);
  string(8bit)|zero seed = [string(8bit)|zero]key->get_private_key();
  if (!seed) error("No private key in %O.\n", eddsa);
  return OctetString(seed)->get_der();
}

//! Creates a SubjectPublicKeyInfo ASN.1 sequence for the given
//! @[eddsa] object. See @rfc{8410:4@}.
Sequence build_public_key(Crypto.Sign.State eddsa)
{
  check_eddsa(eddsa);
  return eddsa->pkcs_public_key();
}

//! Creates a PrivateKeyInfo ASN.1 sequence for the given @[eddsa]
//! object, with the CurvePrivateKey of @[private_key()]. See
//! @rfc{5208:5@} and @rfc{8410:7@}.
Sequence build_private_key(Crypto.Sign.State eddsa)
{
  return Sequence(({
                    Integer(0), // Version
                    eddsa->pkcs_algorithm_identifier(),
                    OctetString(private_key(eddsa)),
                  }));
}
