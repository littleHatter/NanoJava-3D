/* Private natives for the M3G feasibility build. */
static int M3G_copy(Thread *t, Slot *args, Slot *ret)
{
    Object *source = ARG_REF(0);
    if (!source) {
        vm_throw_new(t, "java/lang/NullPointerException", NULL);
        return NATIVE_OK;
    }
    Object *copy = vm_new_object(t, source->cls);
    if (copy)
        memcpy(FIELDS(copy), FIELDS(source), (size_t)source->cls->inst_slots * sizeof(Slot));
    ret->ref = copy;
    return NATIVE_OK;
}

static int M3G_pow(Thread *t, Slot *args, Slot *ret)
{
    (void)t;
    slot_set_double(ret, pow(slot_get_double(args), slot_get_double(args + 2)));
    return NATIVE_OK;
}

static int M3G_inflate(Thread *t, Slot *args, Slot *ret)
{
    Object *output = ARG_REF(0);
    Object *input = ARG_REF(1);
    if (!output || !input) {
        vm_throw_new(t, "java/lang/NullPointerException", NULL);
        return NATIVE_OK;
    }
    ret->i = nj_zlib_inflate(ARRAY_DATA(output, uint8_t), ARRAY_LEN(output),
                             ARRAY_DATA(input, uint8_t), ARRAY_LEN(input));
    return NATIVE_OK;
}
