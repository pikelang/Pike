
//! RSA operations and types as described in PKCS-1.

#pike __REAL_VERSION__
// #pragma strict_types
#require constant(Nettle.Hash)

import Standards.ASN1.Types;

//! Returns the AlgorithmIdentifier as defined in @rfc{5280:4.1.1.2@}.
Sequence algorithm_identifier()
{
  return Sequence( ({ .Identifiers.rsa_id, Null() }) );
}

//! Create a DER-coded RSAPublicKey structure
//! @param rsa
//!   @[Crypto.RSA] object
//! @returns
//!   ASN1 coded RSAPublicKey structure
string public_key(Crypto.RSA rsa)
{
  return Sequence(({ Integer(rsa->get_n()), Integer(rsa->get_e()) }))
    ->get_der();
}

//! Create a DER-coded RSAPrivateKey structure
//! @param rsa
//!   @[Crypto.RSA] object
//! @returns
//!   ASN1 coded RSAPrivateKey structure
string private_key(Crypto.RSA rsa)
{
  Gmp.mpz n = rsa->get_n();
  Gmp.mpz e = rsa->get_e();
  Gmp.mpz d = rsa->get_d();
  Gmp.mpz p = rsa->get_p();
  Gmp.mpz q = rsa->get_q();

  if (!p || !q)
    error("RSA key has no prime factors.\n");

  return Sequence(map(
    ({ 0, n, e, d,
       p, q,
       d % (p - 1), d % (q - 1),
       q->invert(p) % p
    }),
    Integer))->get_der();
}

//! Decode a DER-coded RSAPublicKey structure
//! @param key
//!   RSAPublicKey provided in ASN.1 DER-encoded format
//! @returns
//!   @[Crypto.RSA] object, or @expr{0@} if @[key] isn't an
//!   RSAPublicKey or @[Crypto.RSA.State()->set_public_key()] refuses
//!   the key.
Crypto.RSA.State parse_public_key(string key)
{
  Object a = Standards.ASN1.Decode.simple_der_decode(key);

  if (!a
      || (a->type_name != "SEQUENCE")
      || (sizeof(a->elements) != 2)
      || (sizeof(a->elements->type_name - ({ "INTEGER" }))) )
    return UNDEFINED;

  Crypto.RSA.State rsa = Crypto.RSA();
  if (catch {
      rsa->set_public_key(a->elements[0]->value, a->elements[1]->value);
    })
    return UNDEFINED;
  return rsa;
}

//! Decode a RSAPrivateKey structure
//! @param key
//!   RSAPrivateKey provided in ASN.1 format
//! @returns
//!   @[Crypto.RSA] object
Crypto.RSA.State parse_private_key(Sequence seq)
{
  if ((sizeof(seq->elements) != 9)
      || (sizeof(seq->elements->type_name - ({ "INTEGER" })))
      || seq->elements[0]->value)
    return UNDEFINED;

  Crypto.RSA.State rsa = Crypto.RSA();
  rsa->set_public_key(seq->elements[1]->value, seq->elements[2]->value);
  rsa->set_private_key(seq->elements[3]->value, seq->elements[4..]->value);
  return rsa;
}

//! Decode a DER-coded RSAPrivateKey structure
//! @param key
//!   RSAPrivateKey provided in ASN.1 DER-encoded format
//! @returns
//!   @[Crypto.RSA] object
variant Crypto.RSA.State parse_private_key(string key)
{
  Object a = Standards.ASN1.Decode.simple_der_decode(key);

  if (!a || (a->type_name != "SEQUENCE"))
    return UNDEFINED;
  return parse_private_key([object(Sequence)]a);
}

//! Creates a SubjectPublicKeyInfo ASN.1 sequence for the given @[rsa]
//! object. See @rfc{5280:4.1.2.7@}.
Sequence build_public_key(Crypto.RSA rsa)
{
  return Sequence(({
                    algorithm_identifier(),
                    BitString( public_key(rsa) ),
                  }));
}

//! Creates a PrivateKeyInfo ASN.1 sequence for the given @[rsa]
//! object. See @rfc{5208:5@}.
Sequence build_private_key(Crypto.RSA rsa)
{
  return Sequence(({
                    Integer(0), // Version
                    algorithm_identifier(),
                    OctetString( private_key(rsa) ),
                  }));
}

//! Returns the PKCS-1 algorithm identifier for RSA and the provided
//! hash algorithm. One of @[Crypto.MD2], @[Crypto.MD5], @[Crypto.SHA1],
//! @[Crypto.SHA224], @[Crypto.SHA256], @[Crypto.SHA384],
//! @[Crypto.SHA512], @[Crypto.SHA512_224] or @[Crypto.SHA512_256].
object(Sequence)|zero signature_algorithm_id(Crypto.Hash hash)
{
  switch(hash->name())
  {
  case "md2":
    return Sequence( ({ .Identifiers.rsa_md2_id, Null() }) );
    break;
  case "md5":
    return Sequence( ({ .Identifiers.rsa_md5_id, Null() }) );
    break;
  case "sha1":
    return Sequence( ({ .Identifiers.rsa_sha1_id, Null() }) );
    break;
  case "sha224":
    return Sequence( ({ .Identifiers.rsa_sha224_id, Null() }) );
    break;
  case "sha256":
    return Sequence( ({ .Identifiers.rsa_sha256_id, Null() }) );
    break;
  case "sha384":
    return Sequence( ({ .Identifiers.rsa_sha384_id, Null() }) );
    break;
  case "sha512":
    return Sequence( ({ .Identifiers.rsa_sha512_id, Null() }) );
    break;
  case "sha512-224":
    return Sequence( ({ .Identifiers.rsa_sha512_224_id, Null() }) );
    break;
  case "sha512-256":
    return Sequence( ({ .Identifiers.rsa_sha512_256_id, Null() }) );
    break;
  }
  return 0;
}

//! Returns the PKCS-1 algorithm identifier for RSASSA-PSS and the
//! provided hash algorithm and saltlen.
//!
//! @seealso
//!   @rfc{3447:A.2.3@}
Sequence pss_signature_algorithm_id(Crypto.Hash hash,
				    int(0..)|void saltlen)
{
  if (undefinedp(saltlen)) saltlen = 20;
  array params = ({});
  if (hash->name() != "sha1") {
    array hash_alg = ({ hash->pkcs_hash_id() });
    if (has_prefix(hash->name(), "md")) {
      // RFC 3447 Appendix C:
      //
      //   When id-md2 and id-md5 are used in an AlgorithmIdentifier the
      //   parameters MUST be present and MUST be NULL.
      //
      //   When id-sha1, id-sha256, id-sha384 and id-sha512 are used in an
      //   AlgorithmIdentifier the parameters (which are optional) SHOULD
      //   be omitted. However, an implementation MUST also accept
      //   AlgorithmIdentifier values where the parameters are NULL.
      hash_alg += ({ Null() });
    }
    params = ({ TaggedType0(Sequence(hash_alg)),
		TaggedType1(Sequence(({ .Identifiers.mgf1_id,
					Sequence(hash_alg), }))),
    });
  }
  if (saltlen != 20) {
    params += ({ TaggedType2(Integer(saltlen)) });
  }

  /* NB: We skip the last item since we only support the default anyway.
   *
   * params += ({ TaggedType3(Integer(1)) });
   */
  return Sequence(({ .Identifiers.rsassa_pss_id, Sequence(params), }));
}

// The hash of a HashAlgorithm (RFC 4055:2.1), if Pike has it.
protected object(Crypto.Hash)|zero pss_hash(Object o)
{
  if (o->type_name != "SEQUENCE") return 0;
  array(Object) alg = ([object(Sequence)]o)->elements;
  if (!sizeof(alg) || (sizeof(alg) > 2) ||
      ((sizeof(alg) == 2) && (alg[1]->type_name != "NULL")))
    return 0;
  foreach(({ Crypto.SHA1,
#if constant(Crypto.SHA224)
             Crypto.SHA224,
#endif
             Crypto.SHA256,
#if constant(Crypto.SHA384)
             Crypto.SHA384,
#endif
#if constant(Crypto.SHA512)
             Crypto.SHA512,
#endif
          }), Crypto.Hash h) {
    if (h->pkcs_hash_id() == alg[0]) return h;
  }
  return 0;
}

//! Decodes the RSASSA-PSS signature algorithm identifier, as made by
//! @[pss_signature_algorithm_id()] (@rfc{4055:3.1@}).
//!
//! @returns
//!   Returns an array with the hash and the salt length, or @expr{0@}
//!   if the identifier isn't for RSASSA-PSS or has parameters that
//!   aren't supported: the mask generation function must be MGF1
//!   with the same hash, and the trailer field 1.
array(Crypto.Hash|int(0..))|zero
  parse_pss_signature_algorithm_id(Sequence alg)
{
  array(Object) a = alg->elements;
  if (!sizeof(a) || (sizeof(a) > 2) || (a[0] != .Identifiers.rsassa_pss_id))
    return 0;

  // The defaults, RFC 4055:3.1.
  object(Crypto.Hash)|zero hash = Crypto.SHA1;
  object(Crypto.Hash)|zero mgf1_hash = Crypto.SHA1;
  int(0..) saltlen = 20;

  if (sizeof(a) == 2) {
    if (a[1]->type_name != "SEQUENCE") return 0;
    int last_tag = -1;
    foreach(([object(Sequence)]a[1])->elements, Object p) {
      // NB: The class and tag of a decoded EXPLICIT are in get_cls()
      //     and get_tag(), not in cls and tag.
      if ((p->get_cls() != 2) || !p->constructed) return 0;
      array(Object) contents = ([object(Compound)]p)->elements;
      if (sizeof(contents) != 1) return 0;
      // In order, and each at most once.
      int tag = p->get_tag();
      if (tag <= last_tag) return 0;
      last_tag = tag;
      Object v = contents[0];
      switch(tag) {
      case 0:
        hash = pss_hash(v);
        break;
      case 1:
        if (v->type_name != "SEQUENCE") return 0;
        array(Object) mgf = ([object(Sequence)]v)->elements;
        if ((sizeof(mgf) != 2) || (mgf[0] != .Identifiers.mgf1_id)) return 0;
        mgf1_hash = pss_hash(mgf[1]);
        break;
      case 2:
        if (v->type_name != "INTEGER") return 0;
        int|object(Gmp.mpz) len = ([object(Integer)]v)->value;
        if ((len < 0) || (len > 0xffff)) return 0;
        saltlen = [int(0..)](int)len;
        break;
      case 3:
        if ((v->type_name != "INTEGER") ||
            (([object(Integer)]v)->value != 1))
          return 0;
        break;
      default:
        return 0;
      }
    }
  }
  // Pike's RSASSA-PSS uses the same hash for MGF1.
  if (!hash || (hash != mgf1_hash)) return 0;
  return ({ hash, saltlen });
}

//! Returns the PKCS-1 algorithm identifier for RSAES-OAEP and the
//! provided hash algorithm and label.
//!
//! @seealso
//!   @rfc{3447:A.2.1@}
Sequence oaep_algorithm_id(Crypto.Hash hash, string(8bit)|void label)
{
  if (!label) label = "";
  array params = ({});
  if (hash->name() != "sha1") {
    array hash_alg = ({ hash->pkcs_hash_id() });
    if (has_prefix(hash->name(), "md")) {
      // RFC 3447 Appendix C:
      //
      //   When id-md2 and id-md5 are used in an AlgorithmIdentifier the
      //   parameters MUST be present and MUST be NULL.
      //
      //   When id-sha1, id-sha256, id-sha384 and id-sha512 are used in an
      //   AlgorithmIdentifier the parameters (which are optional) SHOULD
      //   be omitted. However, an implementation MUST also accept
      //   AlgorithmIdentifier values where the parameters are NULL.
      hash_alg += ({ Null() });
    }
    params = ({ TaggedType0(Sequence(hash_alg)),
		TaggedType1(Sequence(({ .Identifiers.mgf1_id,
					Sequence(hash_alg), }))),
    });
  }
  if (label != "") {
    params += ({ TaggedType2(Sequence(({ .Identifiers.pspecified_id,
					 OctetString(label) }))),
    });
  }
  return Sequence(({ .Identifiers.rsaes_oaep_id, Sequence(params), }));
}
