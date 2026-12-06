#!/usr/bin/env python3
"""blob.py <model.tflite> <out.cc>: writes the model as a const byte array in flash (16-byte aligned)."""
import sys
d = open(sys.argv[1], 'rb').read()
with open(sys.argv[2], 'w') as f:
    f.write('extern "C" {\nextern const unsigned int g_model_len = %d;\nalignas(16) extern const unsigned char g_model[] = {\n' % len(d))
    for i in range(0, len(d), 24):
        f.write(','.join(str(b) for b in d[i:i+24]) + ',\n')
    f.write('};\n}\n')
