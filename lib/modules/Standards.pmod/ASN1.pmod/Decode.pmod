#pike __REAL_VERSION__
#pragma strict_types

#ifdef ASN1_DEBUG
#define DBG werror
#else
#define DBG(X ...)
#endif

//! Decodes a DER object.

//! Primitive unconstructed ASN1 data type.
class Primitive (int cls, int tag, string(8bit) raw)
{
  //! @decl inherit Types.Object
  inherit .Types.Object;

  //! Get raw encoded contents of object
  string(8bit) get_der_content() { return raw; }

  protected string _sprintf(int t) {
    return t=='O' && sprintf("%O(%d)", this_program, get_combined_tag());
  }

  array _encode()
  {
    return ({ cls, tag, raw });
  }

  void _decode(array(3: int|string(8bit)) x)
  {
    [ cls, tag, raw ] = x;
  }
}

//! Constructed type
class Constructed (int cls, int tag, string(8bit) raw, array(.Types.Object) elements)
{
  inherit .Types.Compound;
  constant type_name = "CONSTRUCTED";

  //! Get raw encoded contents of object
  string(8bit) get_der_content() { return elements->get_der()*"" + raw; }
}

protected int read_varint(Stdio.Buffer data,
                          void|int(0..1) secure)
{
  int ret, byte;
  do {
    ret <<= 7;
    byte = data->read_int8();
    ret |= (byte & 0x7f);
    if (secure && !ret) {
      error("Non-canonical encoding of integer.\n");
    }
    // Tag numbers are limited to 31 bits, which is far more than
    // any protocol uses.
    if (ret > 0x7fffffff) {
      error("Too large tag number.\n");
    }
  } while (byte & 0x80);
  return ret;
}

// @returns
// @array
//   @elem int 0
//     Class
//   @elem bool 1
//     Constructed
//   @elem int 2
//     Tag
// @endarray
protected array(3: int) read_identifier(Stdio.Buffer data,
                                        void|int(0..1) secure)
{
  int byte = data->read_int8();

  int cls = byte >> 6;
  int constructed = (byte >> 5) & 1;
  int tag = byte & 0x1f;

  if( tag == 0x1f ) {
    tag = read_varint(data, secure);
    if (secure && (tag == (tag & 0x1f)) && (tag != 0x1f)) {
      error("Non-canonical encoding of tag 0x%02x.\n", tag);
    }
  }

  return [array(3:)]({ cls, constructed, tag });
}

//! The maximum nesting depth of the data that @[der_decode()],
//! @[simple_der_decode()] and @[secure_der_decode()] accept. The
//! outermost object is at depth 1, and the elements of a constructed
//! object are one level deeper than the object. Deeper data is
//! rejected like other invalid data.
//!
//! The default is 64. Certificates, CMS messages and PKCS 12 files
//! in common use nest at most about a dozen levels. To allow deeper
//! data, set it with eg @expr{Standards.ASN1.Decode->max_depth = 100;@}.
int(1..) max_depth = 64;

//! @param data
//!   An instance of Stdio.Buffer containing the DER encoded data.
//!
//! @param types
//!   A mapping from combined tag numbers to classes from or derived
//!   from @[Standards.ASN1.Types]. Combined tag numbers may be
//!   generated using @[Standards.ASN1.Types.make_combined_tag].
//!
//! @param secure
//!   Will fail if the encoded ASN.1 isn't in its canonical encoding.
//!
//! @param depth
//!   The nesting depth of the enclosing object, or 0 (the default)
//!   when decoding a top level object. Fails if the data is nested
//!   deeper than @[max_depth].
//!
//! @returns
//!   An object from @[Standards.ASN1.Types] or, either
//!   @[Standards.ASN1.Decode.Primitive] or
//!   @[Standards.ASN1.Decode.Constructed], if the type is unknown.
//!   Throws an exception if the data could not be decoded.
//!
//! @fixme
//!   Handling of implicit and explicit ASN.1 tagging, as well as
//!   other context dependence, is next to non_existant.
.Types.Object der_decode(Stdio.Buffer data,
                         mapping(int:program(.Types.Object)) types,
                         void|int(0..1) secure,
                         void|int(0..) depth)
{
  if (depth >= max_depth)
    error("ASN.1 data nested deeper than %d levels.\n", max_depth);

  [int(0..3) cls, int constructed, int(0..) tag] =
    read_identifier(data, secure);

  int byte = data->read_int8();
  if (byte < 0) error("Truncated ASN.1 data (missing length byte).\n");
  int(0..) len = [int(0..)]byte;
  // if( !cls && !constructed && !tag && !len )
  //   error("End-of-contents not supported.\n");
  if( !cls && !tag )
    error("Tag 0 reserved for BER encoding.\n");
  if (len & 0x80)
  {
    if (len == 0xff)
      error("Illegal size.\n");
    if (len == 0x80)
      error("Indefinite length form not supported.\n");
    if (secure) {
      if (!data->read_int8())
        error("Non-canonical length encoding.\n");
      data->unread(1);
    }
    int new_len = data->read_int(len & 0x7f);
    if (new_len < 0) error("Truncated ASN.1 data (missing length bytes).\n");
    len = [int(0..)]new_len;
    if (secure && (len == (len & 0x7f)))
      error("Non-canonical length encoding.\n");
  }
  DBG("class %O, constructed=%d, tag=%d, length=%d\n",
      ({"universal","application","context","private"})[cls],
      constructed, tag, len);

  data = [object(Stdio.Buffer)]data->read_buffer(len);
  data->set_error_mode(1);

  program(.Types.Object)|zero p = types[ .Types.make_combined_tag(cls, tag) ];

  if (constructed)
  {
    DBG("Decoding constructed %O\n", p);

    if (!p)
    {
      array(.Types.Object) elements = ({ });

      while (sizeof(data))
        elements += ({ der_decode(data, types, secure, depth + 1) });

      if (cls==2 && sizeof(elements)==1)
      {
	// Context-specific constructed compound with a single element.
	// ==> Probably a TaggedType.
	DBG("Probable tagged type.\n");
	return .Types.MetaExplicit(2, tag)(elements[0]);
      }

      DBG("Unknown constructed type.\n");
      return Constructed(cls, tag, (string(8bit))data, elements);
    }

    .Types.Object res = ([program]p)();
    res->cls = cls;
    res->tag = tag;
    res->begin_decode_constructed((string(8bit))data);

    // Ask object which types it expects for field i, decode it, and
    // record the decoded object
    for(int i = 0; sizeof(data); i++)
    {
      DBG("Element %d\n", i);
      res->decode_constructed_element
        (i, der_decode(data, res->element_types(i, types), secure,
                       depth + 1));
    }
    return res;
  }

  DBG("Decoding Primitive\n");

  if (p)
  {
    object(.Types.Object) res = ([program]p)();
    res->cls = cls;
    res->tag = tag;
    // Primitive encodings of constructed types, eg Types.Sequence,
    // decode their contents with this, one level deeper.
    function(Stdio.Buffer, mapping(int:program(.Types.Object)):
             .Types.Object) decoder =
      lambda(Stdio.Buffer d, mapping(int:program(.Types.Object)) t,
             void|int(0..1) s) {
        return der_decode(d, t, s, depth + 1);
      };
    if (!res->decode_primitive((string(8bit))data, decoder,
                              types, secure) &&
        secure) {
      error("Invalid DER encoding.\n");
    }
    return res;
  }

  return Primitive(cls, tag, (string(8bit))data);
}

#define U(x) .Types.make_combined_tag(0, (x))

//! Mapping from standard ASN.1 tag numbers to corresponding object types.
mapping(int:program(.Types.Object)) universal_types =
([ U(1) : .Types.Boolean,
   U(2) : .Types.Integer,
   U(3) : .Types.BitString,
   U(4) : .Types.OctetString,
   U(5) : .Types.Null,
   U(6) : .Types.Identifier,
   // 7 : Object descriptor type
   // 8 : External type / instance-of
   U(9) : .Types.Real,
   U(10) : .Types.Enumerated,
   // 11 : Embedded-pdv
   U(12) : [program(.Types.Object)](mixed).Types.UTF8String,
   // 13 : Relative object identifier
   // 14 : Time
   // 15 : reserved
   U(16) : .Types.Sequence,
   U(17) : .Types.Set,
   U(19) : .Types.PrintableString,
   U(20) : .Types.BrokenTeletexString,
   U(22) : .Types.IA5String,
   U(23) : .Types.UTC,
   U(24) : .Types.GeneralizedTime,
   U(26) : .Types.VisibleString,
   U(28) : .Types.UniversalString,
   // 29 : UnrestrictedCharacterString
   U(30) : .Types.BMPString,
   // 31 : DATE
   // 32 : TIME-OF-DAY
   // 33 : DATE-TIME
   // 34 : DURATION
   // 35 : OID internationalized resource identifier
   // 36 : Relative OID internationalized resource identifier
  ]);

//! decode a DER encoded object using universal data types
//!
//! @param data
//!   a DER encoded object
//!
//! @param types
//!   An optional set of application-specific types. Should map
//!   combined tag numbers to classes from or derived from
//!   @[Standards.ASN1.Types]. Combined tag numbers may be generated
//!   using @[Standards.ASN1.Types.make_combined_tag]. This set is
//!   used to extend @[universal_types].
//!
//! @returns
//!   an object from @[Standards.ASN1.Types] or
//!   either @[Standards.ASN1.Decode.Primitive] or
//!   @[Standards.ASN1.Decode.Constructed] if the type is unknown.
.Types.Object simple_der_decode(string(0..255) data,
				mapping(int:program(.Types.Object))|void types)
{
  types = types ? universal_types+[mapping]types : universal_types;
  return der_decode(Stdio.Buffer(data)->set_error_mode(1), [mapping]types);
}

//! Works just like @[simple_der_decode], except it will return
//! @expr{0@} on errors, including if there is leading or trailing
//! data in the provided ASN.1 @[data].
//!
//! @seealso
//!   @[simple_der_decode]
object(.Types.Object)|zero secure_der_decode(string(0..255) data,
				mapping(int:program(.Types.Object))|void types)
{
  types = types ? universal_types+[mapping]types : universal_types;
  Stdio.Buffer buf = Stdio.Buffer(data)->set_error_mode(1);
  catch {
    .Types.Object ret = der_decode(buf, [mapping]types, 1);
    if( sizeof(buf) ) return 0;
    return ret;
  };
  return 0;
}
