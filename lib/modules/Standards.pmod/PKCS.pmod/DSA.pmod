//! DSA operations as defined in @rfc{2459@}.

/* NOTE: Unlike the functions in RSA.pmod, this function returns
 * an object rather than a string. */

#pike __REAL_VERSION__
// #pragma strict_types
#require constant(Crypto.DSA)

import Standards.ASN1.Types;

//! Returns the AlgorithmIdentifier as defined in
//! @rfc{5280:4.1.1.2@}. Optionally the DSA parameters are included,
//! if a DSA object is given as argument.
Sequence algorithm_identifier(Crypto.DSA|void dsa)
{
  return
    dsa ? dsa->pkcs_algorithm_identifier()
    : Sequence( ({ .Identifiers.dsa_id, Null() }) );
}

//! Generates the DSAPublicKey value, as specified in @rfc{2459@}.
string public_key(Crypto.DSA dsa)
{
  return Integer(dsa->get_y())->get_der();
}


//! Generates the DER-encoded DSA private key in the format used by
//! OpenSSL (and in PEM files as @expr{DSA PRIVATE KEY@}): a sequence
//! of the integers version (0), p, q, g, y and x.
//!
//! @note
//!   Earlier versions of Pike left out the version.
//!   @[parse_private_key()] reads both.
//!
//! @seealso
//!   @[build_private_key()] for PKCS#8.
string private_key(Crypto.DSA dsa)
{
  return Sequence(map( ({ 0, dsa->get_p(), dsa->get_q(), dsa->get_g(),
                          dsa->get_y(), dsa->get_x() }),
                       Integer))->get_der();
}

//! Decodes a DER-encoded DSAPublicKey structure.
//! @param key
//!   DSAPublicKey provided in ASN.1 DER-encoded format
//! @param p
//!   Public parameter p, usually transmitted in the algoritm identifier.
//! @param q
//!   Public parameter q, usually transmitted in the algoritm identifier.
//! @param g
//!   Public parameter g, usually transmitted in the algoritm identifier.
//! @returns
//!   @[Crypto.DSA] object
object(Crypto.DSA)|zero parse_public_key(string key,
                                         Gmp.mpz p, Gmp.mpz q, Gmp.mpz g)
{
  Object a = Standards.ASN1.Decode.simple_der_decode(key);
  if(!a || a->type_name!="INTEGER" ) return 0;

  Crypto.DSA dsa = Crypto.DSA();
  dsa->set_public_key(p, q, g, a->value);
  return dsa;
}

//! Decodes a DSA private key, as made by @[private_key()]: the
//! integers version (0), p, q, g, y and x, or without the version, as
//! earlier versions of Pike made it.
Crypto.DSA parse_private_key(Sequence seq)
{
  array(Object) a = seq->elements;
  if (sizeof(a->type_name - ({ "INTEGER" })))
    return UNDEFINED;
  if (sizeof(a) == 6) {
    if (a[0]->value) return UNDEFINED;
    a = a[1..];
  }
  if (sizeof(a) != 5) return UNDEFINED;

  Crypto.DSA dsa = Crypto.DSA();
  dsa->set_public_key(@ a[..3]->value);
  dsa->set_private_key(a[4]->value);

  return dsa;
}

//! Decodes the private key of a PKCS#8 PrivateKeyInfo for DSA: the
//! DER-encoded integer x.
//!
//! @param p
//! @param q
//! @param g
//!   The parameters of the algorithm identifier.
object(Crypto.DSA)|zero parse_pkcs8_private_key(string(8bit) key,
                                                Gmp.mpz p, Gmp.mpz q,
                                                Gmp.mpz g)
{
  Object x = Standards.ASN1.Decode.simple_der_decode(key);
  if (!x || (x->type_name != "INTEGER")) return 0;

  Crypto.DSA dsa = Crypto.DSA();
  Gmp.mpz x_value = Gmp.mpz(x->value);
  dsa->set_public_key(p, q, g, g->powm(x_value, p));
  dsa->set_private_key(x_value);
  return dsa;
}

//!
variant Crypto.DSA parse_private_key(string key)
{
  Object a = Standards.ASN1.Decode.simple_der_decode(key);

  if (!a || (a->type_name != "SEQUENCE")) {
    return UNDEFINED;
  }
  return parse_private_key([object(Sequence)]a);
}

//! Creates a SubjectPublicKeyInfo ASN.1 sequence for the given @[dsa]
//! object. See @rfc{5280:4.1.2.7@}.
Sequence build_public_key(Crypto.DSA dsa)
{
  return Sequence(({
                    algorithm_identifier(dsa),
                    BitString(public_key(dsa)),
                  }));
}

//! Creates a PrivateKeyInfo ASN.1 sequence for the given @[dsa]
//! object. See @rfc{5208:5@}. The private key is the integer x, as
//! the parameters are in the algorithm identifier.
Sequence build_private_key(Crypto.DSA dsa)
{
  return Sequence(({
                    Integer(0), // Version
                    algorithm_identifier(dsa),
                    OctetString( Integer(dsa->get_x())->get_der() ),
                  }));
}

//! Returns the PKCS-1 algorithm identifier for DSA and the provided
//! hash algorithm. One of @[Crypto.SHA1], @[Crypto.SHA224] or @[Crypto.SHA256].
object(Sequence)|zero signature_algorithm_id(Crypto.Hash hash)
{
  switch(hash->name())
  {
  case "sha1":
    return Sequence( ({ .Identifiers.dsa_sha_id }) );
    break;
  case "sha224":
    return Sequence( ({ .Identifiers.dsa_sha224_id }) );
    break;
  case "sha256":
    return Sequence( ({ .Identifiers.dsa_sha256_id }) );
    break;
  }
  return 0;
}
