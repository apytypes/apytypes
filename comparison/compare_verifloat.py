import verifloat


def create_scalar(val, integer_bits, fractional_bits):
    f = verifloat.FixedFormat(integer_bits, fractional_bits)
    return f(val)


def create_array(val, integer_bits, fractional_bits):
    f = verifloat.FixedFormat(integer_bits, fractional_bits)
    return f(val)
