#cmod_ifdef ARRAY_CLASSIFY
# cmod_undef ARRAY_CLASSIFY
# cmod_undef PIKE_ARRAY_CLASSIFY
#cmod_endif
#cmod_define ARRAY_CLASSIFY(x...) cmod_CONCAT_EVAL(MPI_, name_prefix, ##x)
#cmod_define PIKE_ARRAY_CLASSIFY(x...) cmod_CONCAT_EVAL(MPI., name_prefix, ##x)

    CVAR struct mpi_info i;

/* NB: Text between DOCSTART() and DOCEND() is preprocessed, so it can't
 *     contain any apostrophes. */

/*! @decl protected void create(int(0..) size)
 *! Creates an array with @[size] elements, all set to 0. The size can't
 *! be changed afterwards.
 */
    PIKEFUN void create(int(0..) size)
    flags ID_PROTECTED;
    {
        if (THIS->i.data) Pike_error("create() called twice.\n");
        /* MPI uses int for the number of elements. */
        if (size < 0 || size > INT_MAX)
            SIMPLE_ARG_TYPE_ERROR("create", 1, "int(0..2147483647)");
        if (size) THIS->i.data = xcalloc(size, THIS->i.type_size);
        THIS->i.length = size;
    }

/*! @decl void clear()
 *! Sets all elements of the array to 0.
 */
    PIKEFUN void clear()
    {
        if (!THIS->i.length) return;
        memset(THIS->i.data, 0, THIS->i.length * THIS->i.type_size);
    }

DOCSTART() @decl void assign(PIKE_ARRAY_CLASSIFY(Array) other)
 *! Copies all elements of @[other] to the start of this array. Any
 *! elements after those keep their values.
 *!
 *! @throws
 *!   Throws an error if @[other] has more elements than this array.
DOCEND()
    PIKEFUN void assign(object other)
    {
        struct mpi_info *o = NULL;

        if (other->prog)
            o = get_storage(other, ARRAY_CLASSIFY(Array_program));
        if (!o)
            SIMPLE_ARG_TYPE_ERROR("assign", 1, "inherits(MPI." cmod_STRFY_EVAL(name_prefix) "Array)");
        if (THIS->i.length < o->length)
            Pike_error("Cannot assign from MPI." cmod_STRFY_EVAL(name_prefix) "Array of size %u to MPI." cmod_STRFY_EVAL(name_prefix) "Array of size %u.\n",
                       o->length, THIS->i.length);

        if (o->length)
            memmove(THIS->i.data, o->data, o->length * THIS->i.type_size);
        pop_n_elems(args);
    }

DOCSTART() @decl protected pike_type `[](int(0..) idx)
 *! Returns element @[idx]. The first element is number 0.
 *!
 *! @throws
 *!   Throws an error if there is no such element. Negative indices
 *!   are not supported.
DOCEND()
    PIKEFUN pike_type `[](int idx)
    flags ID_PROTECTED;
    {
        c_type r;

        if (idx < 0 || idx >= (INT_TYPE)THIS->i.length)
            Pike_error("Invalid index %"PRINTPIKEINT"d in MPI." cmod_STRFY_EVAL(name_prefix) "Array of size %u.\n",
                       idx, THIS->i.length);

        r = ((c_type*)THIS->i.data)[idx];
        pop_n_elems(args);
        PUSH(r);
    }

DOCSTART() @decl protected pike_type `[]=(int(0..) idx, pike_type val)
 *! Sets element @[idx] to @[val].
 *!
 *! @returns
 *!   Returns the previous value of the element.
 *!
 *! @throws
 *!   Throws an error if there is no such element. Negative indices
 *!   are not supported.
DOCEND()
    PIKEFUN pike_type `[]=(int idx, pike_type val, mixed|void context,
                           int|void access)
    flags ID_PROTECTED;
    {
        /* context and access are always passed by the interpreter, but are
         * not relevant here. */
        c_type old;

        if (idx < 0 || idx >= (INT_TYPE)THIS->i.length)
            Pike_error("Invalid index %"PRINTPIKEINT"d in MPI." cmod_STRFY_EVAL(name_prefix) "Array of size %u.\n",
                       idx, THIS->i.length);

        old = ((c_type*)THIS->i.data)[idx];
        ((c_type*)THIS->i.data)[idx] = (c_type)val;
        pop_n_elems(args);
        PUSH(old);
    }

DOCSTART() @decl pike_type sum()
 *! Returns the sum of all elements in this array. Only the local array
 *! is used. To add elements from several processes, use
 *! @[MPI.Comm()->Reduce()] with @[MPI.SUM].
DOCEND()
    PIKEFUN pike_type sum()
    {
        unsigned int i;
        sum_type r = 0;

        for (i = 0; i < THIS->i.length; i++) {
            r += ((c_type*)THIS->i.data)[i];
        }

        PUSH(r);
    }

/*! @decl protected int(0..) _sizeof()
 *! Returns the number of elements in this array.
 */
    PIKEFUN int _sizeof()
    flags ID_PROTECTED;
    {
        push_int(THIS->i.length);
    }

DOCSTART() @decl protected array(pike_type) _values()
 *! Returns the elements as a Pike array.
 *!
 *! @example
 *!   array pike_array = values(typed_array);
DOCEND()
    PIKEFUN array _values()
    flags ID_PROTECTED;
    {
        struct array *a;
        unsigned int i;

        push_int(THIS->i.length);
        f_allocate(1);

        a = Pike_sp[-1].u.array;

        for (i = 0; i < THIS->i.length; i++) {
            SET_SVAL((*(ITEM(a)+i)), CPIKE_TYPE, CPIKE_SUBTYPE, U_IND,
                     ((c_type*)THIS->i.data)[i]);
        }
        a->type_field = THIS->i.length ? (1 << CPIKE_TYPE) : 0;
    }

/*! @decl protected mixed cast(string type)
 *! The array can be cast to @expr{array@}, which gives the same result
 *! as @[values()].
 *!
 *! @example
 *!   array pike_array = (array)typed_array;
 */
    PIKEFUN mixed cast(string type)
    flags ID_PROTECTED;
    {
        int to_array = (type == MK_STRING("array"));

        pop_n_elems(args);
        if (to_array)
            apply_current(cmod_CONCAT_EVAL(f_, ARRAY_CLASSIFY(Array_cq__values_fun_num)), 0);
        else
            push_undefined();
    }

    INIT
    {
        THIS->i.type = MPI_DATATYPE;
        THIS->i.type_size = sizeof(c_type);
        THIS->i.shift = MPI_SHIFT;
    }

    EXIT
    {
        if (THIS->i.data) {
            if (!THIS->i.clone) free(THIS->i.data);
            THIS->i.data = NULL;
            THIS->i.length = 0;
        }
    }

#cmod_undef pike_type
#cmod_undef c_type
#cmod_undef sum_type
#cmod_undef name_prefix
#cmod_undef PUSH
#cmod_undef MPI_DATATYPE
#cmod_undef MPI_SHIFT
#cmod_undef CPIKE_TYPE
#cmod_undef CPIKE_SUBTYPE
#cmod_undef U_IND
