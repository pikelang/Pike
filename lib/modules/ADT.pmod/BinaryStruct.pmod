#charset utf-8
#pike __REAL_VERSION__

//! Packed binary records backed by annotated Pike objects.
//!
//! This is an initial implementation. Record classes should inherit
//! @[Record] and have a zero-argument constructor. Classes inheriting
//! @[Serializer.Serializable] directly are also supported.
//! Record constructors bound to an enclosing object are supported.
//! Fields are serialized in ascending annotation key order, without
//! implicit C alignment or padding. Use @[Align] and @[Padding] to
//! specify layout requirements explicitly; native ABI rules are not inferred.
//! @[DecodeContext] and @[Indirect] support reading offset-based files.

//! Base class for BinaryStruct annotations and descriptor objects.
//!
//! @[compile()] rejects BinaryStruct annotations with unsupported versions
//! or without a matching layout rule. Annotations from other APIs can
//! share the same declaration.
class Annotation
{
  inherit Pike.Annotation;

  //! Version of this annotation's BinaryStruct API.
  //! This is schema metadata and is never part of the encoded record.
  constant annotation_api_version = 1;
}

//! Base class for annotated binary records.
//!
//! Inherit this in classes passed to @[compile()]. It provides the
//! serialization callbacks used by the layout compiler and codec.
class Record
{
  inherit Serializer.Serializable;
}

//! Describe a fixed inner dimension of a multidimensional array.
//!
//! Use as the element argument of @[Field] or another @[Array]. @tt{count@}
//! must be positive. @tt{element@} is a numeric format, record program or
//! another Array descriptor. The outer Field count can still be zero or
//! come from an earlier unsigned field; @[LengthOf] counts outer elements.
//! The declared field type selects strings for integer rows or arrays for
//! other rows. Unspecified array element types default to array rows.
//! Byte order, record alignment and element range checks apply recursively.
//!
//! @example
//!   @@ADT.BinaryStruct.Field(10, "array", 2,
//!     ADT.BinaryStruct.Array(3, "i16le")):
//!   array(array(int)) matrix;
class Array
{
  inherit Annotation;
  @constant;

  int count;
  string|program|object element;

  protected void create(int _count, string|program|object _element)
  {
    if (_count <= 0) error("Inner array counts must be positive.\n");
    count = _count;
    element = _element;
  }
}

//! A named record program supplied in @[compile()]'s record_types option.
//!
//! Use where a record program is expected in @[Field], @[Array] or
//! @[TaggedBy].
//! This permits forward and self references without evaluating incomplete
//! class constants while annotations are created. Names are explicit map
//! keys; they are not looked up in the enclosing object or global namespace.
//! A direct self reference can instead use @tt{this_program@} in the
//! annotation; named references also support mutually recursive classes.
class RecordType
{
  inherit Annotation;
  @constant;

  string name;

  protected void create(string _name)
  {
    if (!sizeof(_name)) error("RecordType needs a nonempty name.\n");
    name = _name;
  }
}

//! Set the default byte order of a class or field.
//!
//! Use @tt{big@} or @tt{little@}. A format suffix overrides this annotation.
//! A field annotation also supplies defaults to nested arrays and records;
//! a nested or inherited class's own annotation takes precedence there.
//! Otherwise the enclosing default or compile option applies (initially big).
class ByteOrder
{
  inherit Annotation;
  @constant;

  string order;

  protected void create(string _order)
  {
    if (_order != "big" && _order != "little")
      error("ByteOrder must be big or little.\n");
    order = _order;
  }
}

//! Select a named bit range within an earlier unsigned storage field.
//!
//! Apply together with @tt{Field(key, "bits", "storage_name")@} to an
//! integer variable. Bit zero is the least significant bit of the decoded
//! storage integer, independently of its byte order. @tt{width@} is positive;
//! @tt{offset@} is nonnegative. Set @tt{signed_value@} to one for signed
//! two's-complement interpretation. Ranges must fit the storage unit and
//! cannot overlap other Bits or @[ReservedBits]. Bitfields occupy no bytes.
//! Encoding replaces the selected bits without modifying the source object;
//! unassigned bits retain their value from the storage variable. Named
//! bitfields can be used with @[Magic], @[LengthOf] and @[TaggedBy].
//! Put Magic and LengthOf on named bitfields rather than their storage.
//! Values are extracted on decoding and packed on encoding; assigning a
//! named field does not immediately update the object's storage variable.
class Bits
{
  inherit Annotation;
  @constant;

  int offset;
  int width;
  int signed_value;

  protected void create(int _offset, int _width, void|int _signed_value)
  {
    if (_offset < 0 || _width <= 0 ||
        (_signed_value != 0 && _signed_value != 1))
      error("Bits needs a nonnegative offset, positive width and sign flag.\n");
    offset = _offset;
    width = _width;
    signed_value = _signed_value;
  }
}

//! Specify required bits in an unsigned integer storage field.
//!
//! @tt{mask@} selects bits; @tt{value@} (default zero) must have no other bits set.
//! Encoding supplies these bits; decoding checks them. The mask must fit
//! the storage width and cannot overlap named @[Bits]. Bits outside the
//! mask and named ranges are preserved, not implicitly checked or cleared.
//! Do not combine ReservedBits with Magic or LengthOf on the storage field.
class ReservedBits
{
  inherit Annotation;
  @constant;

  int mask;
  int value;

  protected void create(int _mask, void|int _value)
  {
    if (_mask <= 0 || _value < 0 || (_value & _mask) != _value)
      error("ReservedBits needs a positive mask and a value within it.\n");
    mask = _mask;
    value = _value;
  }
}

//! Describe one field in a binary record.
//!
//! Integer formats are @tt{u8@}, @tt{i8@}, @tt{u16@}, @tt{i16@},
//! @tt{u32@}, @tt{i32@}, @tt{u64@}, and @tt{i64@}. Append @tt{be@}
//! or @tt{le@} to select byte order. Without a suffix, the layout's
//! default byte order is used. IEEE 754 floating-point formats are
//! @tt{f32@} and @tt{f64@}, with the same optional byte-order suffixes.
//! Float fields require float values. Conversion rounds to the wire width;
//! finite overflow is rejected. Infinities, NaNs and signed zero are supported.
//! Decoding precision is limited by the interpreter's native float type.
//! Floating-point array elements require arrays rather than strings.
//!
//! For @tt{bytes@} and @tt{utf8@}, @tt{size@} is either a fixed byte count
//! or the name of an earlier unsigned integer field containing that count.
//! Byte fields contain raw 8-bit strings. UTF-8 fields convert between
//! Unicode strings and strictly validated UTF-8, with no implicit padding
//! or NUL termination. UTF-8 lengths count encoded bytes, not characters.
//! Use @[Extent] for header-inclusive lengths and @[Terminated] for explicit
//! end markers. A terminated field omits its size.
//!
//! For @tt{array@}, @tt{size@} is an element count or the name of an earlier
//! unsigned integer field containing it. @tt{element@} is a numeric format
//! (e.g. @tt{u16be@}), the program of a nested record, or an @[Array]
//! descriptor for another dimension. The declared field type selects
//! @tt{array@} or, for integer elements, @tt{string@} on decoding.
//! String elements must fit Pike's signed 32-bit character range; use an
//! array for wider integer values. Array elements inherit default byte order.
//! Record elements preserve their own alignment and tail padding, and must
//! have a positive minimum size. @[Align] on an array aligns its start.
//!
//! For @tt{object@}, @tt{size@} is the program of a nested annotated record.
//! @[RecordType] names can replace record programs here and in arrays.
//! With @[TaggedBy], omit @tt{size@}; the tag selects the nested record.
//! Only array fields accept an @tt{element@} argument.
//!
//! For @tt{bits@}, @tt{size@} names an earlier unsigned integer storage field.
//! Add @[Bits] to specify the range. Named bitfields have independent keys
//! but consume no bytes; @[Layout.offset_of()] returns their storage offset.
//! Storage fields use unsigned @tt{u8@} through @tt{u64@} formats. Their
//! byte order determines the wire representation of the complete unit.
//!
//! On an inherit, use @tt{binarystruct@} without a size to place the
//! inherited fields as one ordered segment. Keys inside that segment
//! are independent of keys in the derived class. Unannotated inherits
//! share the enclosing key space. Inherited record classes must support
//! @[Serializer.serialize()] and have zero-argument constructors.
//! Compatible overrides retain the inherited field's position; changing
//! its binary annotation or declared type is rejected.
//!
//! @example
//!   class ExtendedPacket {
//!     @@ADT.BinaryStruct.Field(10, "binarystruct"): inherit Packet;
//!     @@ADT.BinaryStruct.Field(20, "u32be"): int extra;
//!   }
//!
//! @example
//!   class Packet {
//!     inherit ADT.BinaryStruct.Record;
//!     @@ADT.BinaryStruct.Field(10, "u16le"): int length;
//!     @@ADT.BinaryStruct.Field(20, "bytes", "length"): string payload;
//!   }
//!   ADT.BinaryStruct.Layout layout = ADT.BinaryStruct.compile(Packet);
class Field
{
  inherit Annotation;
  @constant;

  int key;
  string format;
  int|string|program|object|zero size;
  int has_size;
  string|program|object|zero element;

  protected void create(int _key, string _format,
                        void|int|string|program|object _size,
                        void|string|program|object _element)
  {
    key = _key;
    format = _format;
    size = _size;
    has_size = !zero_type(_size);
    element = _element;
  }
}

//! Include a field when an earlier integer field is nonzero.
//!
//! The source can be a named bitfield. Absent fields decode to zero (0.0
//! for float formats), consume no bytes or alignment padding, and are
//! ignored on encoding.
//! Use @[Unless] for the complementary alternative. Sources are evaluated
//! from their wire values, including Magic and absent-field zero values.
//! LengthOf-derived sources and packed storage with named Bits cannot be
//! used as conditions; use an independent flag or named bit instead.
//! Conditions apply to fields, not inherits or individual Bits definitions.
//! Inline storage with named Bits must remain present. Indirect integer
//! storage can be conditional; its Bits views inherit its presence, including
//! zero values and skipped validation when the storage is absent.
class When
{
  inherit Annotation;
  @constant;

  string field;

  protected void create(string _field)
  {
    if (!sizeof(_field)) error("When needs a source field name.\n");
    field = _field;
  }
}

//! Include a field when an earlier integer field is zero.
//!
//! This is the complement of @[When], with the same absence and ordering
//! rules. A field can have one When or Unless annotation, not both.
class Unless
{
  inherit Annotation;
  @constant;

  string field;

  protected void create(string _field)
  {
    if (!sizeof(_field)) error("Unless needs a source field name.\n");
    field = _field;
  }
}

//! Decode a field at an offset without consuming inline bytes.
//!
//! @tt{offset@} names an earlier unsigned integer field. @tt{origin@} is
//! @tt{root@} (the default, relative to @[DecodeContext.origin()]) or
//! @tt{record@} (relative to this record's start). @[zero] selects the
//! treatment of a zero offset: @tt{follow@} (default), @tt{empty@} for
//! sequences, or @tt{null@} for objects and integers. A null integer read
//! supplies zero without reading target bytes. Empty counted sequences must
//! have a zero payload count. Use with bytes, UTF-8, objects, arrays or signed
//! and unsigned 8/16/32/64-bit integers (not floating-point formats or Bits).
//! Integer peeks retain their format's byte order and can supply offsets,
//! lengths, tags or unsigned storage for named Bits. Guard a peek with When
//! when the source word can also describe inline data rather than an offset.
//! Alignment belongs on the target record, not on the indirect field.
//! Use @[DecodeContext.decode()] for files containing out-of-line data.
//! Layout.decode(Buffer) and Layout.try_decode(Buffer) consume only inline
//! bytes; their snapshot must also contain all referenced bytes. String
//! Layout.decode still requires exactly one inline record, without trailing
//! data. A reference does not imply ownership of its target bytes.
//! Object and record-array target layouts are resolved lazily. Recursive
//! layouts are allowed across indirect references; infinitely recursive
//! inline layouts are errors. A malformed target layout can therefore fail
//! on its first selected use. Cyclic input references are rejected, while
//! repeated references after a target has finished decoding are allowed.
//! Each reference is decoded separately, without sharing result objects.
//! Selected indirect fields are initially decode-only; offset allocation
//! and writing shared or overlapping targets are not implemented. Absent
//! conditional indirect fields do not prevent encoding other fields.
class Indirect
{
  inherit Annotation;
  @constant;

  string offset;
  string origin;
  string zero;

  protected void create(string _offset, void|string _origin,
                        void|string _zero)
  {
    offset = _offset;
    origin = _origin || "root";
    zero = _zero || "follow";
    if (!sizeof(offset) || !has_value(({ "root", "record" }), origin) ||
        !has_value(({ "follow", "empty", "null" }), zero))
      error("Invalid Indirect offset, origin or zero-offset policy.\n");
  }
}

//! Select the unit of a sequence's size or length field.
//!
//! @tt{unit@} is @tt{elements@} or @tt{bytes@}. Arrays default to elements;
//! byte and UTF-8 fields always use bytes. With bytes, @tt{included@} specifies
//! a nonnegative number of header bytes included in the stored length.
//! Include the length field's width and any intervening header or padding
//! explicitly. Padding before or after the sequence is otherwise excluded.
//! @[LengthOf] derives the stored length in these units. A byte-sized array
//! must contain only complete elements within its declared extent.
class Extent
{
  inherit Annotation;
  @constant;

  string unit;
  int included;

  protected void create(string _unit, void|int _included)
  {
    if (!has_value(({ "elements", "bytes" }), _unit) || _included < 0 ||
        (_included && _unit != "bytes"))
      error("Extent needs elements or bytes and nonnegative header bytes.\n");
    unit = _unit;
    included = _included;
  }
}

//! Give each element of a counted record array a slot whose size in bytes
//! comes from an earlier unsigned integer field. Decode skips unused bytes
//! at the end of each slot. Encode writes zeroes there.
class Stride
{
  inherit Annotation;
  @constant;

  string field;

  protected void create(string source)
  {
    if (!sizeof(source)) error("Stride requires a field name.\n");
    field = source;
  }
}

//! Terminate a sequence with an explicit end marker.
//!
//! Use a nonempty 8-bit byte string for bytes or UTF-8, or an integer for
//! a flat integer array. @tt{maximum@} bounds payload bytes or array elements,
//! excluding the marker. Encoding appends the marker and rejects payloads
//! that would terminate early; escaping is not implicit. Decoding consumes
//! the marker but does not return it. Integer markers match whole elements.
//! The Field size must be omitted (use UNDEFINED before an array element
//! format). Extent cannot be combined with Terminated. LengthOf, if used,
//! measures the payload without the marker in the format's default units.
class Terminated
{
  inherit Annotation;
  @constant;

  int|string marker;
  int maximum;

  protected void create(int|string _marker, int _maximum)
  {
    if (_maximum < 0 || (stringp(_marker) &&
        (!sizeof(_marker) || String.width(_marker) != 8)))
      error("Terminated needs a valid marker and nonnegative maximum.\n");
    marker = _marker;
    maximum = _maximum;
  }
}

//! Select a record program or scalar format from an earlier tag field.
//!
//! Use with @tt{Field(key, "object")@}, without a size. @tt{tag@} names an
//! earlier integer or fixed-size byte-string field in the same flattened
//! record. @tt{cases@} maps tag values to zero-argument record programs.
//! A case may also use a @[RecordType] name. Each key must fit the tag's
//! wire format. Unknown tags and objects that
//! do not match the selected program are errors; the tag is not inferred
//! from the object. @[Magic] on the tag supplies its normal wire value.
//!
//! By default the object field uses the largest alignment of its cases;
//! an @[Align] on the field overrides it. Each case retains its own
//! internal alignment and tail padding. Alternative sizes may differ.
//! Discriminators do not add a length prefix or reserve union storage.
//!
//! With @tt{Field(key, "bytes", size)@}, cases select numeric formats or
//! @tt{"bytes"@} for raw data. An optional default format handles tags
//! absent from the mapping. Numeric cases must match the payload size.
//! The Pike field must accept the values of all selected formats.
class TaggedBy
{
  inherit Annotation;
  @constant;

  string tag;
  mapping(int|string:program|RecordType|string) cases;
  string|zero default_format;

  protected void create(string _tag,
                        mapping(int|string:program|RecordType|string) _cases,
                        void|string fallback)
  {
    if (!sizeof(_tag) || (!sizeof(_cases) && !fallback))
      error("TaggedBy needs a tag field and a case or default format.\n");
    tag = _tag;
    cases = _cases + ([]);
    default_format = fallback;
  }
}

//! Derive an unsigned integer field from the length of @tt{target@}.
//!
//! The target must be a byte, UTF-8 or array field in the same flattened
//! record. Arrays count elements, including when represented as strings,
//! unless @[Extent] selects bytes. Bytes and UTF-8 count wire bytes. Included
//! headers are added to the payload length. A variable-sized counted target
//! must name this length field in @tt{Field.size@}; a @[Terminated] target
//! measures its payload without the marker. @tt{maximum@}, when supplied,
//! bounds the stored wire value and must be nonnegative. Decoding rejects
//! larger values even if the payload has not arrived yet.
//! Encoding computes the wire length without modifying the source object,
//! and rejects lengths that exceed the maximum or the integer's range.
//!
//! @example
//!   @@ADT.BinaryStruct.Field(10, "u16be"):
//!   @@ADT.BinaryStruct.LengthOf("payload", 4096): int length;
//!   @@ADT.BinaryStruct.Field(20, "bytes", "length"): string payload;
class LengthOf
{
  inherit Annotation;
  @constant;

  string target;
  int maximum;
  int has_maximum;

  protected void create(string _target, void|int _maximum)
  {
    if (!sizeof(_target)) error("LengthOf needs a target field name.\n");
    if (!zero_type(_maximum) && _maximum < 0)
      error("LengthOf maximum must be nonnegative.\n");
    target = _target;
    maximum = _maximum;
    has_maximum = !zero_type(_maximum);
  }
}

//! Require a fixed wire value on an integer or fixed byte-string field.
//!
//! Encoding writes @tt{value@} without modifying the source object. Decoding
//! checks the wire value before returning a record. Byte-string magic must
//! contain exactly the declared number of bytes; integer magic must fit
//! the field's format. Magic and @[LengthOf] cannot share a field.
class Magic
{
  inherit Annotation;
  @constant;

  int|string value;

  protected void create(int|string _value) { value = _value; }
}

//! Require alignment to a positive power-of-two byte boundary.
//!
//! On a field, insert padding before it relative to the start of its record
//! or annotated inherit segment. Other fields remain packed. On a class,
//! round the record's total size up to this boundary, and use this alignment
//! when the record is nested or inherited as an annotated segment.
//! On an annotated inherit, override the base class's segment alignment.
//! Nested records and segments have their own alignment origins. Ordinary
//! inherits share the enclosing key space and do not retain the base class's
//! record alignment or tail padding; use a binarystruct segment to retain it.
//! A field-level Align overrides a nested record's default alignment.
//! Class alignment does not supply implicit alignment to scalar fields.
class Align
{
  inherit Annotation;
  @constant;

  int bytes;

  protected void create(int _bytes)
  {
    if (_bytes <= 0 || (_bytes & (_bytes - 1)))
      error("Alignment must be a positive power of two.\n");
    bytes = _bytes;
  }
}

//! Reserve bytes without declaring a dummy variable.
//!
//! Use as a standalone class annotation. The sort key shares the containing
//! class's field and inherit key space.
//! Encoding writes zero bytes; decoding ignores their contents. Explicit
//! padding and alignment padding must both be present in a complete record.
//!
//! @example
//!   @@ADT.BinaryStruct.Padding(10, 3);
class Padding
{
  inherit Annotation;
  @constant;

  int key;
  int bytes;

  protected void create(int _key, int _bytes)
  {
    if (_key < 0 || _bytes < 0)
      error("Padding key and byte count must be nonnegative.\n");
    key = _key;
    bytes = _bytes;
  }
}

private string snapshot_bytes(string|Stdio.Buffer input)
{
  if (stringp(input)) return input;
  string|zero snapshot = input->peek(sizeof(input));
  if (zero_type(snapshot))
    error("Binary record buffer changed while taking a snapshot.\n");
  return snapshot;
}

//! A bounded snapshot shared by a record and its indirect targets.
//!
//! A Buffer is snapshotted from its current read position without consuming
//! input. Options are @tt{start@} (lowest permitted input offset,
//! default zero), @tt{origin@} (root offset, default start), and @tt{end@}
//! (exclusive hard bound). An end beyond the available bytes represents an
//! incomplete region. Without an end, missing bytes can still arrive later.
//! Offsets outside explicit bounds are errors; unavailable bytes within
//! bounds cause @[try_decode()] to return zero. A fully available hard-bound
//! region that cannot contain a complete record is invalid, not partial.
//! Create a new snapshot when
//! more data arrives. All offsets refer to the original input string.
//!
//! Limits @tt{max_bytes@}, @tt{max_work@} and @tt{max_depth@} default to
//! 64 MiB of examined data, one million work units and 128 nested records.
//! Repeated references count repeatedly. A work unit is a record, field or
//! array element, including allocation charges. @[metadata] is caller data
//! retained for later interpretation, not an implicit source of field sizes.
class DecodeContext
{
  protected string data;
  protected int lower;
  protected int root_origin;
  protected int upper;
  protected int max_bytes;
  protected int max_work;
  protected int max_depth;
  protected int bytes_left;
  protected int work_left;
  protected int depth;
  protected int missing;
  protected mapping(object:int) offsets = ([]);
  protected mapping(object:multiset(int)) active = ([]);
  protected object root;

  //! Caller-supplied data for interpreting the decoded record.
  mixed metadata;

  protected void create(string|Stdio.Buffer input, void|mapping options)
  {
    options = options || ([]);
    data = snapshot_bytes(input);
    if (String.width(data) != 8)
      error("DecodeContext requires an 8-bit input string.\n");
    lower = options->start;
    root_origin = has_index(options, "origin") ? options->origin : lower;
    upper = has_index(options, "end") ? options->end : -1;
    max_bytes = has_index(options, "max_bytes") ? options->max_bytes :
                                                 64 * 1024 * 1024;
    max_work = has_index(options, "max_work") ? options->max_work : 1000000;
    max_depth = has_index(options, "max_depth") ? options->max_depth : 128;
    if (lower < 0 || root_origin < lower ||
        (has_index(options, "end") &&
         (upper < root_origin || upper < lower)) ||
        max_bytes < 0 || max_work < 0 || max_depth < 1)
      error("Invalid DecodeContext bounds or limits.\n");
    metadata = options->metadata;
    reset();
  }

  protected void reset()
  {
    bytes_left = max_bytes;
    work_left = max_work;
    depth = 0;
    missing = 0;
    active = ([]);
  }

  string bytes() { return data; }

  //! The input offset used as the base for root-relative references.
  int origin() { return root_origin; }

  int start() { return lower; }
  int end() { return upper < 0 ? sizeof(data) : min(upper, sizeof(data)); }
  int limit() { return upper; }
  object|zero root_record() { return root; }

  //! Check permissions and availability without reading or allocating.
  int range(int pos, int size)
  {
    if (pos < lower || size < 0 ||
        (upper >= 0 && (pos > upper || size > upper - pos)))
      error("Binary reference exceeds its permitted input region.\n");
    return pos <= end() && size <= end() - pos;
  }

  void charge(int bytes, void|int work)
  {
    if (bytes < 0 || work < 0 || bytes > bytes_left || work > work_left)
      error("Binary decoding work or byte limit exceeded.\n");
    bytes_left -= bytes;
    work_left -= work;
  }

  void enter(Layout layout, int pos)
  {
    if (active[layout] && active[layout][pos])
      error("Cyclic binary record reference at offset %d.\n", pos);
    if (depth >= max_depth) error("Binary decoding depth limit exceeded.\n");
    charge(0, 1);
    if (!active[layout]) active[layout] = (<>);
    active[layout][pos] = 1;
    depth++;
  }

  void leave(Layout layout, int pos)
  {
    active[layout][pos] = 0;
    if (!sizeof(active[layout])) m_delete(active, layout);
    depth--;
  }
  void unavailable() { missing = 1; }
  int needs_input() { return missing; }
  void remember(object record, int pos) { offsets[record] = pos; }

  //! Return the absolute input offset of a record from the latest
  //! successful decode, including its nested and indirectly decoded records.
  int offset_of(object record)
  {
    if (!has_index(offsets, record)) error("Record is not in this context.\n");
    return offsets[record];
  }

  //! Decode at a root-relative offset, or return zero on incomplete input.
  //! Failed attempts preserve the previously successful root and offsets.
  object|zero try_decode(Layout layout, void|int offset)
  {
    mapping(object:int) previous = offsets;
    array parsed;
    reset();
    offsets = ([]);
    mixed failure = catch {
      int pos = root_origin + offset;
      if (range(pos, 0)) parsed = layout->parse(data, pos, end(), this);
      if (!parsed && upper >= 0 && sizeof(data) >= upper)
        error("Incomplete record in a complete bounded input region.\n");
    };
    if (failure || !parsed) {
      offsets = previous;
      if (failure) throw(failure);
      return 0;
    }
    root = parsed[0];
    return root;
  }

  //! Decode one record without requiring it to occupy the entire snapshot.
  object decode(Layout layout, void|int offset)
  {
    object result = try_decode(layout, offset);
    if (!result) error("Incomplete binary record or referenced target.\n");
    return result;
  }
}

private multiset(program) class_modifiers = (< Align, ByteOrder, Padding >);
private multiset(program) inherit_modifiers = (< Align, Field >);
private multiset(program) field_modifiers = (<
  Field, When, Unless, Indirect, Bits, ReservedBits, ByteOrder, Magic,
  LengthOf, Align, TaggedBy, Extent, Stride, Terminated
>);
private multiset(program) element_descriptors = (< Array, RecordType >);

//! A compiled layout for one record class.
class Layout
{
  // Empty values have narrower types; use parameter types for reflection.
  protected mixed string_field_type =
    __get_first_arg_type(typeof(lambda(string value) {})) | typeof(0);
  protected mixed array_field_type =
    __get_first_arg_type(typeof(lambda(array value) {})) | typeof(0);
  protected program record_program;
  protected array(mapping(string:mixed)) fields = ({});
  protected mapping(string:mapping(string:mixed)) by_name = ([]);
  protected string default_order;
  protected int fixed_size;
  protected int variable_size;
  protected int record_alignment;
  protected int has_indirect;
  protected array(mapping(string:mixed)) operations;
  // Per-compile graph, retaining bound constructor contexts and byte order.
  protected mapping(program:mapping(string:Layout)) layout_cache;

  protected program resolve_record_type(mixed p, mapping options)
  {
    if ((objectp(p) && object_program(p) == RecordType) ||
        (mappingp(p) && has_index(p, "record_type"))) {
      string name = mappingp(p) ? p->record_type : p->name;
      p = (options->record_types || ([]))[name];
      if (!programp(p)) error("Unknown binary record type %O.\n", name);
    }
    if (!programp(p)) error("Expected a binary record program.\n");
    return p;
  }

  protected Layout nested_layout(program p, mapping options,
                                  void|multiset(program) ancestors)
  {
    if (ancestors && ancestors[(program)p])
      error("Recursive binary object layout for %O.\n", p);
    string order = options->byte_order;
    if (layout_cache[p] && layout_cache[p][order])
      return layout_cache[p][order];
    return Layout(p, options, ancestors, layout_cache);
  }

  // Track alignment origins separately from the enclosing byte stream.
  protected class Position
  {
    int pos;
    array(int) origins = ({ 0 });

    int padding(mapping operation)
    {
      int bytes;
      if (operation->op == "padding") bytes = operation->bytes;
      else {
        int alignment = operation->alignment || 1;
        bytes = (-(pos - origins[-1])) & (alignment - 1);
      }
      pos += bytes;
      if (operation->op == "begin") origins += ({ pos });
      else if (operation->op == "end") origins = origins[..<1];
      return bytes;
    }
  }

  protected string class_order(program p, string fallback)
  {
    object annotation =
      modifier(Program.annotations((program)p, 1), ByteOrder, "class");
    return annotation ? annotation->order : fallback;
  }

  protected int class_alignment(program p)
  {
    object annotation =
      modifier(Program.annotations((program)p, 1), Align, "class");
    return annotation ? annotation->bytes : 1;
  }

  protected array(mapping(string:mixed))
    layout_operations(array(mapping) items, int alignment)
  {
    array(mapping(string:mixed)) result =
      ({ ([ "op": "begin", "alignment": alignment ]) });
    foreach (items, mapping item)
      if (item->items)
        result += layout_operations(item->items, item->alignment);
      else result += ({ item });
    return result + ({ ([ "op": "end", "alignment": alignment ]) });
  }

  protected int minimum_field_size(mapping field)
  {
    if (field->format == "bits" || field->indirect || field->condition)
      return 0;
    if (field->terminated) return sizeof(field->marker_wire);
    if (field->format == "object") return field->minimum_size;
    if (is_sequence(field)) {
      if (!intp(field->size)) return 0;
      if (field->unit == "bytes") return field->size - field->included;
      return field->size * field->element_minimum;
    }
    return field->info->width;
  }

  protected void check_annotation(mixed annotation, multiset(program) supported,
                                  string where)
  {
    if (!objectp(annotation)) return;
    program kind = object_program(annotation);
    if (!Program.inherits(kind, Annotation)) return;

    mixed version = kind->annotation_api_version;
    if (version != Annotation.annotation_api_version)
      error("Unsupported BinaryStruct annotation API version %O on %s.\n",
            version, where);
    if (!supported[kind])
      error("Unsupported BinaryStruct annotation %O on %s.\n", kind, where);
  }

  protected void check_annotations(mixed annotations, multiset(program) supported,
                                   string where)
  {
    if (arrayp(annotations))
      foreach (annotations, mixed annotation)
        check_annotation(annotation, supported, where);
  }

  protected object|zero modifier(mixed annotations, program kind,
                                 string where)
  {
    object found;
    if (arrayp(annotations))
      foreach (annotations, mixed annotation)
        if (objectp(annotation) && object_program(annotation) == kind) {
          if (found) error("Multiple %O annotations on %s.\n", kind, where);
          found = annotation;
        }
    return found;
  }

  protected object|zero field_annotation(mixed annotations, string where)
  {
    object found;
    if (arrayp(annotations))
      foreach (annotations, mixed annotation) {
        if (objectp(annotation) && object_program(annotation) == Field) {
          if (found) error("Multiple binary fields on %s.\n", where);
          found = annotation;
        }
      }
    if (found && found->key < 0)
      error("Negative binary field key on %s.\n", where);
    return found;
  }

  protected array(mapping(string:mixed)) flatten(array(mapping) items)
  {
    array(mapping(string:mixed)) result = ({});
    foreach (items, mapping item)
      result += item->items ? flatten(item->items) : ({ item });
    return result;
  }

  // Compare inherit overrides by shape, not descriptor object identity.
  protected mixed element_schema(mixed element, string name,
                                   void|multiset(object) seen)
  {
    check_annotation(element, element_descriptors, name);
    if (objectp(element) && object_program(element) == RecordType)
      return ([ "record_type": element->name ]);
    if (!objectp(element) || object_program(element) != Array) return element;
    if (seen && seen[element])
      error("Recursive array descriptor on %O.\n", name);
    seen = (seen || (<>)) + (< element >);
    if (element->count <= 0)
      error("Inner array count on %O must be positive.\n", name);
    return ([ "count": element->count,
              "element": element_schema(element->element, name, seen) ]);
  }

  protected array(mapping(string:mixed))
    collect_schema(program p, string fallback)
  {
    array class_annotations = Program.annotations((program)p, 1) || ({});
    check_annotations(class_annotations, class_modifiers,
                      sprintf("class %O", p));
    string order = class_order(p, fallback);
    mapping(string:mapping(string:mixed)) actual = ([]);
    mapping(string:int) name_counts = ([]);
    Serializer.serialize(p(),
      lambda(mixed value, string name, mixed symbol_type,
             mixed annotations, mixed inherited_annotations) {
        if (!sizeof(name) || name[0] == 0) return;
        name_counts[name]++;
        check_annotations(annotations, field_modifiers,
                          sprintf("field %O", name));
        object found = field_annotation(annotations, sprintf("%O", name));
        object when = modifier(annotations, When, name);
        object unless = modifier(annotations, Unless, name);
        if (when && unless)
          error("When and Unless cannot share field %O.\n", name);
        object indirect = modifier(annotations, Indirect, name);
        object bits = modifier(annotations, Bits, name);
        object reserved = modifier(annotations, ReservedBits, name);
        object byte_order = modifier(annotations, ByteOrder, name);
        object magic = modifier(annotations, Magic, name);
        object length = modifier(annotations, LengthOf, name);
        object alignment = modifier(annotations, Align, name);
        object tagged = modifier(annotations, TaggedBy, name);
        object extent = modifier(annotations, Extent, name);
        object stride = modifier(annotations, Stride, name);
        object terminated = modifier(annotations, Terminated, name);
        if (!found) {
          if (magic || length || alignment || tagged || extent ||
              terminated || byte_order || bits || reserved || indirect ||
              when || unless || stride)
            error("Binary field modifiers on %O need a Field annotation.\n",
                  name);
          return;
        }
        if (has_index(actual, name))
          error("Ambiguous binary field name %O.\n", name);
        actual[name] = ([ "key": found->key, "name": name,
                         "format": found->format,
                         "size": element_schema(found->size, name),
                         "has_size": found->has_size,
                         "element": element_schema(found->element, name),
                         "type": symbol_type,
                         "condition": when ? when->field :
                                      unless && unless->field,
                         "inverted": !!unless,
                         "indirect": !!indirect,
                         "offset": indirect && indirect->offset,
                         "origin": indirect && indirect->origin,
                         "zero": indirect && indirect->zero,
                         "has_bits": !!bits,
                         "bit_offset": bits && bits->offset,
                         "bit_width": bits && bits->width,
                         "bit_signed": bits && bits->signed_value,
                         "reserved_mask": reserved && reserved->mask,
                         "reserved_value": reserved && reserved->value,
                         "byte_order": byte_order && byte_order->order,
                         "alignment": alignment ? alignment->bytes : 0,
                         "has_magic": !!magic,
                         "magic": magic && magic->value,
                         "length_of": length && length->target,
                         "has_maximum": length && length->has_maximum,
                         "maximum": length && length->maximum,
                         "has_extent": !!extent,
                         "stride": stride && stride->field,
                         "unit": extent && extent->unit,
                         "included": extent ? extent->included : 0,
                         "terminated": !!terminated,
                         "marker": terminated && terminated->marker,
                         "limit": terminated && terminated->maximum,
                         "tag": tagged && tagged->tag,
                         "default_format": tagged && tagged->default_format,
                         "cases": tagged && map(tagged->cases,
                           lambda(mixed reference) {
                             return element_schema(reference, name);
                           }) ]);
      });
    foreach (indices(actual), string name)
      if (name_counts[name] != 1)
        error("Ambiguous binary field name %O.\n", name);

    array(mapping(string:mixed)) items = ({});
    foreach (class_annotations, mixed annotation)
      if (objectp(annotation) && object_program(annotation) == Padding)
        items += ({ ([ "key": annotation->key, "op": "padding",
                       "bytes": annotation->bytes ]) });
    multiset(string) inherited_names = (<>);
    array(program) bases = Program.inherit_list((program)p);
    array annotations = Program.inherit_annotations((program)p);
    foreach (bases; int i; program base) {
      // The reflection API includes the base class's own annotations.
      // Remove those occurrences to distinguish an inherit override.
      array own = annotations[i] || ({});
      foreach (Program.annotations((program)base, 1) || ({}), mixed annotation)
        if (objectp(annotation) &&
            class_modifiers[object_program(annotation)]) {
          int at = search(own, annotation);
          if (at >= 0)
            own = (at ? own[..at-1] : ({})) + own[at+1..];
        }
      check_annotations(own, inherit_modifiers, sprintf("inherit %O", base));
      object segment = field_annotation(own, "inherit");
      object alignment = modifier(own, Align, "inherit");
      if (alignment && !segment)
        error("Align on an inherit requires a binarystruct segment.\n");
      if (segment && (segment->format != "binarystruct" ||
                      segment->has_size))
        error("An inherited segment needs binarystruct without a size.\n");
      if (base != Serializer.Serializable &&
          !Program.inherits(base, Serializer.Serializable)) {
        if (segment) error("Inherited segment %O is not Serializable.\n", base);
        continue;
      }
      array(mapping(string:mixed)) inherited = collect_schema(base, order);
      foreach (flatten(inherited), mapping field) {
        if (field->op) continue;
        string name = field->name;
        if (inherited_names[name])
          error("Ambiguous inherited binary field %O.\n", name);
        inherited_names[name] = 1;
        mapping replacement = actual[name];
        if (!replacement ||
            !equal(replacement,
                   field - ([ "scope_order": field->scope_order ])))
          error("Incompatible override of binary field %O.\n", name);
        m_delete(actual, name);
      }
      if (segment)
        items += ({ ([ "key": segment->key, "items": inherited,
                       "alignment": alignment ? alignment->bytes :
                                      class_alignment(base) ]) });
      else
        items += inherited;
    }
    foreach (values(actual), mapping field) field->scope_order = order;
    items += values(actual);
    array(int) keys = map(items, lambda(mapping item) { return item->key; });
    sort(keys, items);
    for (int i = 1; i < sizeof(keys); i++)
      if (keys[i] == keys[i - 1])
        error("Duplicate binary field key %d in %O.\n", keys[i], p);
    return items;
  }

  protected mapping(string:mixed) number_format(string format, string order)
  {
    int sign;
    int bits;
    string suffix = "";
    int matched = sscanf(format, "%c%d%s", sign, bits, suffix);
    if (matched < 2 || (sign != 'u' && sign != 'i' && sign != 'f') ||
        !has_value(sign == 'f' ? ({ 32, 64 }) : ({ 8, 16, 32, 64 }),
                   bits) ||
        (suffix != "" && suffix != "be" && suffix != "le"))
      error("Invalid numeric format %O.\n", format);
    return ([ "width": bits / 8,
              "signed": sign == 'i', "float": sign == 'f',
              "order": suffix == "" ? order :
                       suffix == "be" ? "big" : "little" ]);
  }

  protected string encode_integer(int value, mapping(string:mixed) info)
  {
    int bits = info->bits || 8 * info->width;
    int limit = 1 << (bits - (info->signed ? 1 : 0));
    if (value < (info->signed ? -limit : 0) || value >= limit)
      error("Integer %d is out of range for %d-bit %s field.\n",
            value, bits, info->signed ? "signed" : "unsigned");

    if (value < 0) value += 1 << bits;
    Stdio.Buffer result = Stdio.Buffer();
    for (int i = 0; i < info->width; i++) {
      int shift = 8 * (info->order == "big" ? info->width - i - 1 : i);
      result->add(sprintf("%c", (value >> shift) & 255));
    }
    return (string)result;
  }

  protected int decode_integer(string data, int pos,
                               mapping(string:mixed) info)
  {
    int value = 0;
    for (int i = 0; i < info->width; i++) {
      int at = pos + (info->order == "big" ? i : info->width - i - 1);
      value = (value << 8) | data[at];
    }
    if (info->signed && value >= (1 << (8 * info->width - 1)))
      value -= 1 << (8 * info->width);
    return value;
  }

  protected float decode_float(string data, int pos, mapping info)
  {
    string format = sprintf("%%%s%dF", info->order == "little" ? "-" : "",
                            info->width);
    return array_sscanf(data[pos..pos + info->width - 1], format)[0];
  }

  protected string encode_number(mixed value, mapping info)
  {
    if (!info->float) {
      if (!intp(value)) error("Integer field requires an integer.\n");
      return encode_integer(value, info);
    }
    if (!floatp(value)) error("Float field requires a float.\n");
    string format = sprintf("%%%s%dF", info->order == "little" ? "-" : "",
                            info->width);
    string wire = sprintf(format, value);
    float decoded = decode_float(wire, 0, info);
    if (value - value == 0.0 && decoded - decoded != 0.0)
      error("Finite float overflows the wire format.\n");
    return wire;
  }

  protected int|float decode_number(string data, int pos, mapping info)
  {
    return info->float ? decode_float(data, pos, info) :
                         decode_integer(data, pos, info);
  }

  protected int is_sequence(mapping field)
  {
    return has_value(({ "bytes", "utf8", "array" }), field->format);
  }

  protected void compile_array(mapping field, void|mapping options,
                                multiset(program) ancestors,
                                void|int deferred)
  {
    string name = field->name;
    if (mappingp(field->element) &&
        has_index(field->element, "record_type"))
      field->element = resolve_record_type(field->element, options);
    field->string_result = field->type <= string_field_type;
    if (mappingp(field->element)) {
      mapping descriptor = field->element;
      if (!(field->type <= array_field_type))
        error("Multidimensional field %O must be declared as an array.\n",
              name);
      mixed continuation = __low_check_call(typeof(predef::`[]),
                                            field->type);
      if (!continuation)
        error("Cannot determine the element type of %O.\n", name);
      mixed element_type = __get_return_type(
        __low_check_call(continuation, typeof(0)));
      // A generic array has mixed elements. Default its rows to arrays.
      if (array_field_type <= element_type) element_type = array_field_type;
      mapping nested = ([ "name": name + "[]", "format": "array",
                          "size": descriptor->count,
                          "element": descriptor->element,
                          "type": element_type, "order": field->order ]);
      compile_array(nested, options, ancestors, deferred);
      field->nested_array = nested;
      field->element_minimum = minimum_field_size(nested);
      field->default_alignment = nested->default_alignment;
      if (nested->variable_size && (!intp(field->size) || field->size))
        field->variable_size = 1;
    } else if (programp(field->element)) {
      if (!(field->type <= array_field_type))
        error("Record array %O must be declared as an object array.\n", name);
      if (deferred) {
        field->element_options = options;
        // Indirect fields consume no inline bytes. Resolve actual sizes
        // and reject zero-size elements before reading the target array.
        field->element_minimum = 1;
        field->default_alignment = 1;
        field->variable_size = 1;
        return;
      }
      Layout layout = nested_layout(field->element, options, ancestors);
      if (layout->uses_indirect()) has_indirect = 1;
      field->element_layout = layout;
      field->element_minimum = layout->minimum_size();
      if (!field->element_minimum)
        error("Record array %O needs a positive minimum element size.\n",
              name);
      field->default_alignment = layout->alignment();
      if (layout->is_variable_size() &&
          (!intp(field->size) || field->size))
        field->variable_size = 1;
    } else if (stringp(field->element)) {
      if (!field->string_result &&
          !(field->type <= array_field_type))
        error("Numeric array %O must be declared as an array "
              "or string.\n", name);
      field->element_info = number_format(field->element, field->order);
      if (field->string_result && field->element_info->float)
        error("Float array %O cannot be represented as a string.\n", name);
      field->element_minimum = field->element_info->width;
      field->default_alignment = 1;
    } else error("Array %O needs a numeric format, record program "
                 "or Array descriptor.\n", name);
  }

  protected void resolve_array(mapping field)
  {
    if (field->nested_array) {
      resolve_array(field->nested_array);
      field->element_minimum = minimum_field_size(field->nested_array);
    } else if (field->element_options && !field->element_layout) {
      Layout layout = nested_layout(field->element, field->element_options);
      int minimum = layout->minimum_size();
      if (!minimum)
        error("Record array %O needs a positive minimum element size.\n",
              field->name);
      field->element_layout = layout;
      field->element_minimum = minimum;
    }
  }

  protected int sequence_count(mapping field, mapping values)
  {
    mixed count = intp(field->size) ? field->size : values[field->size];
    if (!intp(count) || count < field->included)
      error("Invalid length for %O.\n", field->name);
    return count - field->included;
  }

  protected void check_array_value(mapping field, mixed value)
  {
    if (field->string_result ? !stringp(value) : !arrayp(value))
      error("Field %O must contain %s.\n", field->name,
            field->string_result ? "a string" : "an array");
  }

  protected int array_stride(mapping field, mapping values)
  {
    int stride = values[field->stride];
    if (stride < field->element_minimum)
      error("Stride for %O is smaller than its minimum element size.\n",
            field->name);
    return stride;
  }

  protected string encode_array(mapping field, mixed value, int count,
                                void|int stride)
  {
    check_array_value(field, value);
    if (sizeof(value) != count)
      error("Element count of %O does not match %d.\n", field->name, count);
    Stdio.Buffer result = Stdio.Buffer();
    for (int i = 0; i < count; i++) {
      mixed item = value[i];
      if (field->terminated && item == field->marker)
        error("Reserved end marker in field %O.\n", field->name);
      if (field->nested_array) {
        result->add(encode_array(field->nested_array, item,
                                 field->nested_array->size));
      } else if (field->element_layout) {
        if (!objectp(item))
          error("Element %d of %O must be an object.\n", i, field->name);
        string payload = (string)field->element_layout->encode(item);
        if (stride && sizeof(payload) > stride)
          error("Element %d of %O exceeds its stride.\n", i, field->name);
        result->add(payload);
        if (stride) result->add("\0" * (stride - sizeof(payload)));
      } else {
        result->add(encode_number(item, field->element_info));
      }
    }
    return (string)result;
  }

  protected mixed array_result(mapping field, array result)
  {
    if (!field->string_result) return result;
    foreach (result; int i; int item)
      if (item < -0x80000000 || item > 0x7fffffff)
        error("Element %d of %O does not fit a Pike character.\n",
              i, field->name);
    return (string)result;
  }

  protected array(mixed)|zero parse_element(mapping field, string data,
                                            int pos, int end,
                                            DecodeContext context)
  {
    context->charge(0, 1);
    if (field->nested_array)
      return parse_array(field->nested_array, data, pos,
                         field->nested_array->size, end, context);
    if (field->element_layout)
      return field->element_layout->parse(data, pos, end, context);
    int width = field->element_info->width;
    if (!context->range(pos, width) || width > end - pos) return 0;
    context->charge(width);
    return ({ decode_number(data, pos, field->element_info), width });
  }

  protected array(mixed)|zero parse_array(mapping field, string data,
                                          int pos, int count, int end,
                                          DecodeContext context,
                                          void|int stride)
  {
    // Bound allocation by the available input, including for bignum counts.
    if (count > (end - pos) / (stride || field->element_minimum)) return 0;
    context->charge(0, count);
    array result = allocate(count);
    int start = pos;
    for (int i = 0; i < count; i++) {
      array(mixed)|zero item =
        parse_element(field, data, pos, stride ? pos + stride : end, context);
      if (!item) {
        if (stride && !context->needs_input())
          error("Element %d of %O exceeds its stride.\n", i, field->name);
        return 0;
      }
      if (item[1] <= 0) error("Zero-size array element in %O.\n", field->name);
      result[i] = item[0];
      if (stride) context->charge(stride - item[1]);
      pos += stride || item[1];
    }
    return ({ array_result(field, result), pos - start });
  }

  protected array(mixed)|zero parse_byte_array(mapping field, string data,
                                          int pos, int end,
                                            DecodeContext context)
  {
    array result = ({});
    int start = pos;
    while (pos < end) {
      array(mixed)|zero item = parse_element(field, data, pos, end, context);
      if (!item) {
        if (context->needs_input()) return 0;
        error("Byte extent of %O ends in a partial element.\n", field->name);
      }
      if (item[1] <= 0) error("Zero-size array element in %O.\n", field->name);
      result += ({ item[0] });
      pos += item[1];
    }
    return ({ array_result(field, result), pos - start });
  }

  protected array(mixed)|zero parse_terminated(mapping field, string data,
                                               int pos, int end,
                                            DecodeContext context)
  {
    if (field->format != "array") {
      int width = sizeof(field->marker_wire);
      int available = min(end - pos, field->limit + width);
      for (int i = 0; i + width <= available; i += 256) {
        // Include enough overlap to match markers crossing a window edge.
        int window = min(available - i, 255 + width);
        context->charge(window, 1);
        int at = search(data, field->marker_wire, pos + i, pos + i + window);
        if (at >= 0) {
          int length = at - pos;
          string bytes = length ? data[pos..at - 1] : "";
          return ({ field->format == "utf8" ? utf8_to_string(bytes) : bytes,
                    length + width, length });
        }
      }
      if (end - pos >= field->limit + width)
        error("Unterminated field %O exceeds its maximum.\n", field->name);
      return 0;
    }
    array result = ({});
    int start = pos;
    while (1) {
      array(mixed)|zero item = parse_element(field, data, pos, end, context);
      if (!item) return 0;
      pos += item[1];
      if (item[0] == field->marker)
        return ({ array_result(field, result), pos - start, sizeof(result) });
      if (sizeof(result) >= field->limit)
        error("Unterminated field %O exceeds its maximum.\n", field->name);
      result += ({ item[0] });
    }
  }

  protected void compile_tagged(mapping field, void|mapping options,
                                multiset(program) ancestors)
  {
    string name = field->name;
    int scalar = field->format == "bytes";
    mapping tag = by_name[field->tag];
    if (!tag || !((tag->info && !tag->info->float) ||
                  (tag->format == "bytes" && !tag->terminated &&
                   !tag->tag && intp(tag->size))))
      error("Tag for %O must name an earlier integer or fixed byte field.\n",
            name);
    if (scalar && (field->terminated || field->has_magic))
      error("Tagged byte field %O cannot use Terminated or Magic.\n", name);
    if (!scalar &&
        (field->has_size || !sizeof(field->cases) || field->default_format))
      error("Tagged object %O needs cases and cannot specify a size.\n", name);

    mapping cases = ([]);
    field->layouts = cases;
    int common_size = -1;
    int minimum = -1;
    int alignment = 1;
    foreach (field->cases; mixed key; mixed p) {
      if (tag->info) {
        if (!intp(key)) error("Tag case for %O must be an integer.\n", name);
        encode_integer(key, tag->info);
      } else if (!stringp(key) || String.width(key) != 8 ||
                 sizeof(key) != tag->size - tag->included)
        error("Tag case for %O must match its fixed byte size.\n", name);
      if (scalar) {
        if (!stringp(p))
          error("Tagged byte case for %O needs a scalar format.\n", name);
        cases[key] = p == "bytes" ? 0 : number_format(p, field->order);
        continue;
      }
      p = resolve_record_type(p, options);
      if (field->indirect) {
        field->layouts[key] = p;
        continue;
      }
      Layout layout = nested_layout(p, options, ancestors);
      if (layout->uses_indirect()) has_indirect = 1;
      field->layouts[key] = layout;
      int size = layout->byte_size();
      if (layout->is_variable_size() ||
          (common_size >= 0 && common_size != size))
        field->variable_size = 1;
      common_size = size;
      int lower = layout->minimum_size();
      minimum = minimum < 0 ? lower : min(minimum, lower);
      alignment = max(alignment, layout->alignment());
    }
    if (scalar) {
      if (field->default_format && field->default_format != "bytes")
        field->default_codec = number_format(field->default_format,
                                             field->order);
    } else {
      if (field->indirect) field->layout_options = options;
      field->minimum_size = minimum;
      field->default_alignment = alignment;
    }
    tag->tagged_fields = (tag->tagged_fields || ({})) + ({ field });
  }

  protected int|string object_tag(mapping field, mapping values)
  {
    mixed tag = values[field->tag];
    if (!has_index(field->layouts, tag) && !field->default_format)
      error("Unknown tag %O for binary field %O.\n", tag, field->name);
    return tag;
  }

  protected mapping|zero scalar_case(mapping field, mapping values)
  {
    int|string tag = object_tag(field, values);
    return has_index(field->layouts, tag) ? field->layouts[tag] :
                                           field->default_codec;
  }

  protected Layout object_layout(mapping field, mapping values)
  {
    if (!field->tag) {
      if (!field->layout)
        field->layout = nested_layout(field->size, field->layout_options);
      return field->layout;
    }
    mixed tag = object_tag(field, values);
    mixed layout = field->layouts[tag];
    if (programp(layout))
      field->layouts[tag] = layout =
        nested_layout(layout, field->layout_options);
    return layout;
  }

  protected int present(mapping field, mapping values)
  {
    if (field->format == "bits" && field->storage->condition)
      return present(field->storage, values);
    if (!field->condition) return 1;
    mixed flag = values[field->condition];
    if (!intp(flag))
      error("Condition %O must contain an integer.\n", field->condition);
    return field->inverted ? !flag : !!flag;
  }

  protected void compile_condition(mapping field)
  {
    if (!field->condition) return;
    mapping source = by_name[field->condition];
    if (!source || source->ordinal >= field->ordinal || !source->info ||
        source->info->float)
      error("Condition on %O needs an earlier integer field.\n", field->name);
    if (source->length_of || source->used_bits)
      error("Condition needs an independent integer or named bitfield.\n");
    if (field->format == "bits" || (field->used_bits && !field->indirect))
      error("Conditions cannot make Bits or inline storage optional.\n");
    if (!field->indirect) {
      field->variable_size = 1;
      variable_size = 1;
    }
  }

  protected void compile_indirect(mapping field)
  {
    mapping offset = by_name[field->offset];
    if (!offset || !offset->info || offset->info->signed ||
        offset->info->float)
      error("Indirect offset must name an earlier unsigned integer.\n");
    int integer = field->info && !field->info->float &&
                  field->format != "bits";
    if (!is_sequence(field) && field->format != "object" && !integer)
      error("Indirect requires an integer, sequence or object field.\n");
    if (field->alignment)
      error("Align belongs on the indirect target record.\n");
    if ((field->zero == "empty" && !is_sequence(field)) ||
        (field->zero == "null" && field->format != "object" && !integer))
      error("Indirect zero policy does not match the field format.\n");
    has_indirect = 1;
  }

  protected void compile_bits(mapping field)
  {
    string name = field->name;
    mapping storage = by_name[field->size];
    if (!field->has_bits || !field->has_size || !storage ||
        storage->format == "bits" || !storage->info ||
        storage->info->signed || storage->info->float)
      error("Bits field %O needs Bits and an earlier unsigned storage.\n",
            name);
    if (field->alignment || field->byte_order || field->reserved_mask)
      error("Alignment, byte order and reserved bits belong on storage.\n");
    if (field->bit_offset < 0 || field->bit_width <= 0 ||
        field->bit_offset + field->bit_width > 8 * storage->info->width)
      error("Bit range of %O exceeds its storage.\n", name);
    int mask = ((1 << field->bit_width) - 1) << field->bit_offset;
    if (mask & ((storage->used_bits || 0) | storage->reserved_mask))
      error("Overlapping bit range on %O.\n", name);
    storage->used_bits = (storage->used_bits || 0) | mask;
    field->storage = storage;
    field->bit_mask = mask;
    field->info = ([ "width": 0, "bits": field->bit_width,
                     "signed": field->bit_signed ]);
  }

  protected void compile_sequence(mapping field, void|mapping options,
                                   multiset(program) ancestors)
  {
    string name = field->name;
    field->unit = field->unit ||
                  (field->format == "array" ? "elements" : "bytes");
    if (field->format != "array" && field->unit != "bytes")
      error("Only array field %O can count elements.\n", name);
    if (field->terminated) {
      if (field->has_size || field->has_extent)
        error("Terminated field %O cannot have a size or Extent.\n", name);
      field->variable_size = !!field->limit;
      if (field->variable_size) variable_size = 1;
    } else {
      if (!field->has_size)
        error("Sequence %O needs a size or length field.\n", name);
      if (intp(field->size)) {
        if (field->size < field->included)
          error("Invalid fixed extent for %O.\n", name);
      } else if (stringp(field->size)) {
        mapping length_field = by_name[field->size];
        if (!length_field || !length_field->info ||
            length_field->info->signed || length_field->info->float)
          error("Length for %O must name an earlier unsigned integer.\n",
                name);
        length_field->sized_fields =
          (length_field->sized_fields || ({})) + ({ field });
        variable_size = 1;
      } else error("Sequence %O needs a count or length field name.\n", name);
    }
    if (field->format == "array") {
      compile_array(field, options, ancestors, field->indirect);
      if (field->stride) {
        mapping source = by_name[field->stride];
        if (field->terminated || field->unit != "elements" ||
            !programp(field->element))
          error("Stride on %O requires a counted record array.\n", name);
        if (!source || !source->info || source->info->signed ||
            source->info->float || source->format == "bits" ||
            source->condition || source->length_of)
          error("Stride for %O requires an earlier unconditional unsigned "
                "integer field.\n", name);
        field->variable_size = 1;
      }
      if (!field->terminated && field->unit == "bytes" &&
          intp(field->size)) {
        int bytes = field->size - field->included;
        if (!field->variable_size && bytes % field->element_minimum)
          error("Fixed byte extent of %O splits an element.\n", name);
        // An explicit byte extent fixes the size even for variable records.
        field->variable_size = 0;
      }
      if (field->variable_size) variable_size = 1;
    } else if (field->format == "utf8" &&
               !(field->type <= string_field_type))
      error("UTF-8 field %O must be declared as a string.\n", name);
    if (field->terminated) {
      if (field->format == "array") {
        if (!field->element_info || field->element_info->float ||
            !intp(field->marker))
          error("Array end markers require flat integer field %O.\n", name);
        field->marker_wire = encode_integer(field->marker, field->element_info);
      } else {
        if (!stringp(field->marker))
          error("Byte end marker for %O must be a byte string.\n", name);
        field->marker_wire = field->marker;
      }
    }
  }

  protected void create(program _record_program, void|mapping options,
                        void|multiset(program) ancestors,
                        void|mapping cache)
  {
    layout_cache = cache || ([]);
    options = (options || ([])) + ([]);
    if (has_index(options, "record_types")) {
      if (!mappingp(options->record_types))
        error("record_types must map names to record programs.\n");
      options->record_types = options->record_types + ([]);
      foreach (options->record_types; mixed name; mixed p)
        if (!stringp(name) || !sizeof(name) || !programp(p))
          error("record_types must map nonempty names to record programs.\n");
    }
    record_program = _record_program;
    if (ancestors && ancestors[(program)record_program])
      error("Recursive binary object layout for %O.\n", record_program);
    ancestors = (ancestors || (<>)) + (< (program)record_program >);
    default_order = options && has_index(options, "byte_order") ?
                    options->byte_order : "big";
    if (default_order != "big" && default_order != "little")
      error("byte_order must be big or little.\n");

    string cache_order = default_order;
    default_order = class_order(record_program, default_order);
    record_alignment = class_alignment(record_program);
    array(mapping(string:mixed)) schema =
      collect_schema(record_program, default_order);
    fields = filter(flatten(schema),
                    lambda(mapping item) { return !item->op; });

    for (int i = 0; i < sizeof(fields); i++) {
      mapping(string:mixed) field = fields[i];
      string name = field->name;
      field->ordinal = i;
      field->order = field->byte_order || field->scope_order || default_order;
      mapping field_options = (options || ([])) +
                              ([ "byte_order": field->order ]);
      if (field->byte_order && (field->format == "utf8" ||
          (field->format == "bytes" && !field->tag)))
        error("ByteOrder has no meaning for byte field %O.\n", name);
      if (has_index(by_name, name))
        error("Duplicate binary field name %O.\n", name);

      if (field->element && field->format != "array")
        error("Only array field %O can specify an element format.\n", name);
      if (field->tag && field->format != "object" && field->format != "bytes")
        error("TaggedBy on %O requires an object or byte field.\n", name);
      if ((field->has_extent || field->terminated) && !is_sequence(field))
        error("Sequence modifiers require a sequence field on %O.\n", name);
      if (field->stride && field->format != "array")
        error("Stride on %O requires a counted record array.\n", name);
      if (field->has_bits && field->format != "bits")
        error("Bits on %O requires the bits format.\n", name);
      int previous_variable = variable_size;
      if (field->format == "bits") {
        if (!stringp(field->size))
          error("Bits field %O must name its storage.\n", name);
        compile_bits(field);
      } else if (is_sequence(field)) {
        compile_sequence(field, field_options, ancestors);
        if (field->tag) compile_tagged(field, field_options, ancestors);
      } else if (field->format == "object") {
        if (field->tag) compile_tagged(field, field_options, ancestors);
        else {
          field->size = resolve_record_type(field->size, field_options);
          if (field->indirect) field->layout_options = field_options;
          else {
            field->layout = nested_layout(field->size, field_options,
                                          ancestors);
            if (field->layout->uses_indirect()) has_indirect = 1;
            field->minimum_size = field->layout->minimum_size();
            field->default_alignment = field->layout->alignment();
            field->variable_size = field->layout->is_variable_size();
          }
        }
        if (field->variable_size) variable_size = 1;
      } else {
        if (field->has_size)
          error("Numeric field %O cannot have a byte size.\n", name);
        field->info = number_format(field->format, field->order);
      }
      if (field->indirect) {
        compile_indirect(field);
        variable_size = previous_variable;
        field->variable_size = 0;
        field->default_alignment = 1;
      }
      if (field->reserved_mask) {
        if (!field->info || field->info->signed || field->info->float ||
            field->reserved_mask >= (1 << (8 * field->info->width)))
          error("ReservedBits on %O needs an unsigned storage unit.\n", name);
      }
      by_name[name] = field;
    }

    foreach (fields, mapping field) compile_condition(field);
    foreach (fields, mapping field) {
      string name = field->name;
      if (field->tag && field->format == "bytes" &&
          (by_name[field->tag]->length_of || by_name[field->tag]->used_bits))
        error("Tag for %O needs an independent value or named bitfield.\n",
              name);
      if (field->stride && by_name[field->stride]->used_bits)
        error("Stride for %O cannot use packed bit storage.\n", name);
      if (field->used_bits && (field->has_magic || field->length_of))
        error("Magic and LengthOf belong on named bits of %O.\n", name);
      if (field->reserved_mask && (field->has_magic || field->length_of))
        error("ReservedBits cannot share Magic or LengthOf on %O.\n", name);
      if (field->has_magic) {
        if (field->length_of)
          error("Field %O cannot have both Magic and LengthOf.\n", name);
        if (field->format == "bytes") {
          if (!intp(field->size) || !stringp(field->magic) ||
              String.width(field->magic) != 8 ||
              field->terminated ||
              sizeof(field->magic) != field->size - field->included)
            error("Magic for %O must match its fixed byte size.\n", name);
        } else if (field->info && !field->info->float && intp(field->magic)) {
          encode_integer(field->magic, field->info);
        } else {
          error("Magic for %O needs an integer or fixed byte field.\n", name);
        }
      }
      if (field->length_of) {
        if (!field->info || field->info->signed || field->info->float)
          error("LengthOf field %O must be an unsigned integer.\n", name);
        mapping target = by_name[field->length_of];
        if (!target || !is_sequence(target) ||
            (!target->terminated && stringp(target->size) &&
             target->size != name))
          error("LengthOf target for %O must be a fixed sequence or "
                "a sequence sized by %O.\n", name, name);
        if (target->included &&
            !has_value(field->sized_fields || ({}), target))
          field->sized_fields = (field->sized_fields || ({})) + ({ target });
      }
    }
    foreach (fields, mapping field)
      if (!field->alignment)
        field->alignment = field->default_alignment || 1;
    operations = layout_operations(schema, record_alignment);
    Position position = Position();
    foreach (operations, mapping operation) {
      if (operation->condition) continue;
      position->padding(operation);
      if (!operation->op) position->pos += minimum_field_size(operation);
    }
    fixed_size = position->pos;
    if (!layout_cache[record_program]) layout_cache[record_program] = ([]);
    layout_cache[record_program][cache_order] = this;
  }

  //! Return the record's explicitly declared alignment, or one if packed.
  int alignment() { return record_alignment; }

  //! Whether this layout or any nested layout can use indirect fields.
  int uses_indirect() { return has_indirect; }

  //! Return the fixed inline size, or zero for variable/conditional layouts.
  int byte_size() { return variable_size ? 0 : fixed_size; }

  //! Return whether the encoded size depends on a variable-sized field.
  int is_variable_size() { return variable_size; }

  //! Return a lower bound on encoded size, including required padding.
  int minimum_size() { return fixed_size; }

  //! Return the offset of a field whose preceding sizes are fixed.
  int offset_of(string name)
  {
    if (by_name[name] && by_name[name]->format == "bits")
      return offset_of(by_name[name]->storage->name);
    Position position = Position();
    foreach (operations, mapping operation) {
      position->padding(operation);
      if (operation->op) continue;
      if (operation->name == name) {
        if (operation->condition)
          error("Offset of conditional field %O depends on its presence.\n",
                name);
        if (operation->indirect)
          error("Indirect field %O has no inline offset.\n", name);
        return position->pos;
      }
      if (!operation->indirect &&
          ((is_sequence(operation) && stringp(operation->size)) ||
           operation->variable_size))
        error("Offset of %O depends on a variable field.\n", name);
      position->pos += minimum_field_size(operation);
    }
    error("Unknown binary field %O.\n", name);
  }

  //! Encode an object to a byte string or append it to @[output].
  string|Stdio.Buffer encode(object value, void|Stdio.Buffer output)
  {
    if (object_program(value) != (program)record_program)
      error("Object does not match this binary layout.\n");
    mapping(string:mixed) values = ([]);
    Serializer.serialize(value,
      lambda(mixed field_value, string name, mixed symbol_type,
             mixed annotations, mixed inherited_annotations) {
        if (has_index(by_name, name)) values[name] = field_value;
      });

    // Determine presence in wire order, before validating any payloads.
    mapping(string:int) active = ([]);
    foreach (fields, mapping field) {
      string name = field->name;
      if (!present(field, values)) {
        values[name] = 0;
        continue;
      }
      active[name] = 1;
      if (field->indirect)
        error("Encoding an indirect field needs offset allocation.\n");
      if (field->has_magic) values[name] = field->magic;
      if (field->reserved_mask) {
        encode_integer(values[name], field->info);
        values[name] = (values[name] & ~field->reserved_mask) |
                       field->reserved_value;
      }
    }
    foreach (fields, mapping field) {
      if (!active[field->name]) continue;
      if (field->format == "utf8") {
        if (!stringp(values[field->name]))
          error("Field %O must contain a string.\n", field->name);
        values[field->name] = string_to_utf8(values[field->name]);
      } else if (field->format == "array")
        check_array_value(field, values[field->name]);
    }
    mapping(string:string) payloads = ([]);
    foreach (fields, mapping field) {
      if (!active[field->name] || !is_sequence(field)) continue;
      mixed data = values[field->name];
      if (field->format == "bytes") {
        mapping codec = field->tag && scalar_case(field, values);
        if (codec) data = encode_number(data, codec);
        else if (!stringp(data) || String.width(data) != 8)
          error("Field %O must contain an 8-bit byte string.\n", field->name);
      }
      int stride;
      if (field->stride) {
        stride = array_stride(field, values);
        encode_integer(stride, by_name[field->stride]->info);
      }
      string payload = field->format == "array" ?
        encode_array(field, data, sizeof(data), stride) : data;
      if (field->terminated) {
        if (sizeof(data) > field->limit)
          error("Field %O exceeds its maximum.\n", field->name);
        if (field->format != "array" &&
            search(payload + field->marker_wire, field->marker_wire) !=
              sizeof(payload))
          error("Reserved end marker in field %O.\n", field->name);
      }
      payloads[field->name] = payload;
    }
    foreach (fields, mapping field)
      if (active[field->name] && field->length_of) {
        mapping target = by_name[field->length_of];
        int length = active[target->name] ?
          (target->unit == "bytes" ? sizeof(payloads[target->name]) :
                                    sizeof(values[target->name])) +
          target->included : 0;
        if (field->has_maximum && length > field->maximum)
          error("Length of %O exceeds maximum %d.\n",
                field->length_of, field->maximum);
        values[field->name] = length;
      }

    // Validate storage before inserting named ranges; preserve other bits.
    foreach (fields, mapping field)
      if (active[field->name] && (field->used_bits || field->reserved_mask))
        encode_integer(values[field->name], field->info);
    foreach (fields, mapping field)
      if (active[field->name] && field->format == "bits") {
        mixed item = values[field->name];
        if (!intp(item)) error("Bitfield %O needs an integer.\n", field->name);
        encode_integer(item, field->info);
        string storage = field->storage->name;
        values[storage] = (values[storage] & ~field->bit_mask) |
                         ((item << field->bit_offset) & field->bit_mask);
      }
    foreach (fields, mapping field)
      if (active[field->name] && field->reserved_mask)
        values[field->name] =
          (values[field->name] & ~field->reserved_mask) | field->reserved_value;

    Stdio.Buffer result = Stdio.Buffer();
    Position position = Position();
    foreach (operations, mapping(string:mixed) field) {
      if (!field->op && !active[field->name]) continue;
      result->add("\0" * position->padding(field));
      if (field->op) continue;
      string name = field->name;
      if (!has_index(values, name)) error("Missing field %O.\n", name);
      mixed field_value = values[name];
      if (is_sequence(field)) {
        string payload = payloads[name];
        if (field->terminated) result->add(payload, field->marker_wire);
        else {
          int length = sequence_count(field, values);
          int actual = field->unit == "bytes" ? sizeof(payload) :
                                                sizeof(field_value);
          if (actual != length)
            error("Length of %O does not match %d.\n", name, length);
          result->add(payload);
        }
      } else if (field->format == "object") {
        if (!objectp(field_value))
          error("Field %O must contain an object.\n", name);
        result->add((string)object_layout(field, values)->encode(field_value));
      } else {
        result->add(encode_number(field_value, field->info));
      }
      position->pos = sizeof(result);
    }
    string bytes = (string)result;
    if (output) {
      output->add(bytes);
      return output;
    }
    return bytes;
  }

  //! Return the number of bytes required by @[value].
  int size_of(object value) { return sizeof((string)encode(value)); }

  protected array(mixed)|zero parse_value(mapping field, string data,
      int pos, int end, mapping values, DecodeContext context)
  {
    context->charge(0, 1);
    mixed value;
    int length;
    int measured;
    if (field->format == "bits") {
      int item = (values[field->storage->name] & field->bit_mask) >>
                 field->bit_offset;
      if (field->bit_signed && item >= (1 << (field->bit_width - 1)))
        item -= 1 << field->bit_width;
      value = item;
      length = 0;
    } else if (is_sequence(field)) {
      if (field->format == "array") resolve_array(field);
      if (field->terminated) {
        array(mixed)|zero terminated =
          parse_terminated(field, data, pos, end, context);
        if (!terminated) return 0;
        value = terminated[0];
        length = terminated[1];
        measured = terminated[2];
      } else {
        int extent = sequence_count(field, values);
        int stride = field->stride ? array_stride(field, values) : 0;
        mapping codec = field->tag && scalar_case(field, values);
        if (codec && extent != codec->width)
          error("Payload size of %O does not match the selected codec.\n",
                field->name);
        int minimum = field->unit == "bytes" ? extent :
                        extent * (stride || field->element_minimum);
        if (!context->range(pos, minimum) || minimum > end - pos) return 0;
        if (field->format == "array") {
          array(mixed)|zero sequence = field->unit == "bytes" ?
            parse_byte_array(field, data, pos, pos + extent, context) :
            parse_array(field, data, pos, extent, end, context, stride);
          if (!sequence) return 0;
          value = sequence[0];
          length = sequence[1];
        } else {
          length = extent;
          context->charge(length);
          if (codec) value = decode_number(data, pos, codec);
          else {
            string bytes = length ? data[pos..pos + length - 1] : "";
            value = field->format == "utf8" ? utf8_to_string(bytes) : bytes;
          }
        }
        measured = extent + field->included;
      }
    } else if (field->format == "object") {
      array(mixed)|zero nested =
        object_layout(field, values)->parse(data, pos, end, context);
      if (!nested) return 0;
      value = nested[0];
      length = nested[1];
    } else {
      length = field->info->width;
      if (!context->range(pos, length) || length > end - pos) return 0;
      context->charge(length);
      value = decode_number(data, pos, field->info);
    }
    return ({ value, length, measured });
  }

  // Shared by parent layouts to decode nested fields in one pass.
  array(mixed)|zero parse(string data, void|int start, void|int end,
                          void|DecodeContext context)
  {
    context = context || DecodeContext(data);
    if (data != context->bytes())
      error("Record data does not match its decoding context.\n");
    if (zero_type(end)) end = context->end();
    if (end > context->end()) end = context->end();
    if (!context->range(start, 0)) return 0;
    context->enter(this, start);
    array result;
    mixed failure = catch { result = parse_record(data, start, end, context); };
    context->leave(this, start);
    if (failure) throw(failure);
    return result;
  }

  protected array(mixed)|zero parse_record(string data, int start, int end,
                                            DecodeContext context)
  {
    if (start < 0 || end < 0) error("Negative binary record offset.\n");
    if (end > sizeof(data) || start > end) return 0;
    mapping(string:mixed) values = ([]);
    mapping(string:int) sequence_lengths = ([]);
    Position position = Position();
    foreach (operations, mapping(string:mixed) field) {
      if (!field->op && !present(field, values)) {
        context->charge(0, 1);
        if (field->info && field->info->float) values[field->name] = 0.0;
        else values[field->name] = 0;
        if (is_sequence(field)) sequence_lengths[field->name] = 0;
        continue;
      }
      position->padding(field);
      int pos = start + position->pos;
      if (pos > end) return 0;
      if (field->op) continue;
      array item;
      if (field->indirect) {
        int offset = values[field->offset];
        if (!offset && field->zero != "follow") {
          context->charge(0, 1);
          if (is_sequence(field) && !field->terminated &&
              sequence_count(field, values))
            error("Null reference has a nonempty sequence count.\n");
          item = ({ field->zero == "null" ? 0 :
                    field->format == "array" && !field->string_result ?
                      ({}) : "", 0, 0 });
        } else {
          int target = offset + (field->origin == "root" ?
                       context->origin() : start);
          if (!context->range(target, 0)) {
            context->unavailable();
            return 0;
          }
          item = parse_value(field, data, target, context->end(), values,
                             context);
        }
      } else item = parse_value(field, data, pos, end, values, context);
      if (!item) {
        if (field->indirect) context->unavailable();
        return 0;
      }
      values[field->name] = item[0];
      if (is_sequence(field)) sequence_lengths[field->name] = item[2];
      int length = field->indirect ? 0 : item[1];
      position->pos += length;
      mixed field_value = values[field->name];
      if (field->reserved_mask &&
          (field_value & field->reserved_mask) != field->reserved_value)
        error("Invalid reserved bits in %O.\n", field->name);
      if (field->has_magic && field_value != field->magic)
        error("Invalid magic in binary field %O.\n", field->name);
      if (field->has_maximum && field_value > field->maximum)
        error("Length field %O exceeds maximum %d.\n",
              field->name, field->maximum);
      foreach (field->sized_fields || ({}), mapping sized)
        if (!sized->condition && field_value < sized->included)
          error("Length of %O is smaller than its included header.\n",
                sized->name);
      // Reject unknown tags as soon as the discriminator has arrived.
      foreach (field->tagged_fields || ({}), mapping tagged)
        if (!tagged->condition) object_tag(tagged, values);
    }

    foreach (fields, mapping field)
      if (present(field, values) && field->length_of &&
          values[field->name] != sequence_lengths[field->length_of])
        error("Length field %O does not match %O.\n",
              field->name, field->length_of);

    object result = record_program();
    Serializer.deserialize(result,
      lambda(mixed setter, string name, mixed symbol_type,
             mixed annotations, mixed inherited_annotations) {
        if (functionp(setter) && has_index(values, name))
          setter(values[name]);
      });
    context->remember(result, start);
    return ({ result, position->pos });
  }

  //! Decode one record. A byte string must contain exactly one record.
  object decode(string|Stdio.Buffer input)
  {
    array(mixed)|zero parsed = parse(snapshot_bytes(input));
    if (!parsed) error("Incomplete binary record.\n");
    if (stringp(input) && parsed[1] != sizeof(input))
      error("Trailing data after binary record.\n");
    if (objectp(input)) input->consume(parsed[1]);
    return parsed[0];
  }

  //! Decode one record if complete. Partial input leaves @[input] intact.
  object|zero try_decode(Stdio.Buffer input)
  {
    array(mixed)|zero parsed = parse(snapshot_bytes(input));
    if (!parsed) return 0;
    input->consume(parsed[1]);
    return parsed[0];
  }
}

//! Compile annotations into a reusable layout descriptor.
//!
//! @[options] may contain @tt{"byte_order"@}, either @tt{"big"@}
//! (the default) or @tt{"little"@}. @[ByteOrder] annotations override
//! this default; explicit format suffixes have highest priority.
//! @tt{record_types@} maps nonempty names to record programs for
//! @[RecordType] references. The map is copied, preserving bound record
//! constructors. Indirect target layouts are resolved on first use and
//! cached within this compilation graph, separately for each byte order.
//! No global layout cache is maintained.
Layout compile(program record_program, void|mapping options)
{
  return Layout(record_program, options);
}
