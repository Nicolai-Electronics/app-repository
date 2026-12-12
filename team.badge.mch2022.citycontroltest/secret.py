def get_secret():
    s0 = "$hlWAF5qAbrAp4ek*N--4Gm0s"
    s1 = 'g<*,1?\x02\x19q\x0c-#\x05\x03:XG,HIPt\tM'

    return "".join([chr(ord(a) ^ ord(b)) for a, b in zip(s0, s1)])
