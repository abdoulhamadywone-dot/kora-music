#!/usr/bin/env python3
# Packs the YAMNet sound-event classifier (Apache 2.0, github.com/tensorflow/models,
# research/audioset/yamnet; weights from storage.googleapis.com/audioset/yamnet.h5) into the
# compact file the plug-in embeds: batch-norm folded into the convolutions, then 8-bit weights
# with one scale per output channel.
#   python3 pack_yamnet.py yamnet.h5 resources/yamnet-int8.bin
# Layout (little-endian): "DMDYAMN1", uint32 version (1), uint32 classes (521), then for each
# layer: int8 weights, float32 scales (one per output channel), float32 biases.
#   layer 1      conv 3x3, 1 -> 32         weights [32][9]
#   layers 2-14  depthwise 3x3 (C)         weights [C][9]
#                pointwise 1x1 (C -> F)    weights [C][F]   (scales per F)
#   logits       dense 1024 -> 521         weights [1024][521]
import struct, sys
import numpy as np
import h5py

EPS = 1e-4
DEFS = [(1, 64), (2, 128), (1, 128), (2, 256), (1, 256), (2, 512), (1, 512), (1, 512),
        (1, 512), (1, 512), (1, 512), (2, 1024), (1, 1024)]


def quant(w, axis_out):
    """int8 per output channel; w is float64, axis_out the output-channel axis."""
    w = np.moveaxis(w, axis_out, -1)
    scale = np.abs(w).reshape(-1, w.shape[-1]).max(0) / 127.0
    scale[scale == 0] = 1.0
    q = np.clip(np.round(w / scale), -127, 127).astype(np.int8)
    return np.moveaxis(q, -1, axis_out), scale.astype(np.float32)


def main(src, dst):
    f = h5py.File(src, 'r')
    g = lambda n: np.array(f[n], dtype=np.float64)

    def fold(pre):
        m, v, b = g(pre + '/moving_mean:0'), g(pre + '/moving_variance:0'), g(pre + '/beta:0')
        s = 1.0 / np.sqrt(v + EPS)
        return s, b - m * s

    out = bytearray(b'DMDYAMN1' + struct.pack('<II', 1, 521))

    def put(q, scale, bias):
        out.extend(q.astype(np.int8).tobytes())
        out.extend(scale.astype('<f4').tobytes())
        out.extend(np.asarray(bias, dtype='<f4').tobytes())

    k = g('layer1/conv/layer1/conv/kernel:0')             # [3][3][1][32]
    s, b = fold('layer1/conv/bn/layer1/conv/bn')
    w = (k[:, :, 0, :] * s).reshape(9, 32).T               # [32][9]
    q, sc = quant(w, 0)
    put(q, sc, b)
    for i, (stride, nf) in enumerate(DEFS):
        L = 'layer%d' % (i + 2)
        dk = g(f'{L}/depthwise_conv/{L}/depthwise_conv/depthwise_kernel:0')   # [3][3][C][1]
        s, b = fold(f'{L}/depthwise_conv/bn/{L}/depthwise_conv/bn')
        w = (dk[:, :, :, 0] * s).reshape(9, -1).T          # [C][9]
        q, sc = quant(w, 0)
        put(q, sc, b)
        pk = g(f'{L}/pointwise_conv/{L}/pointwise_conv/kernel:0')[0, 0]       # [C][F]
        s, b = fold(f'{L}/pointwise_conv/bn/{L}/pointwise_conv/bn')
        assert pk.shape[1] == nf
        q, sc = quant(pk * s, 1)
        put(q, sc, b)
    q, sc = quant(g('logits/logits/kernel:0'), 1)          # [1024][521]
    put(q, sc, g('logits/logits/bias:0'))
    open(dst, 'wb').write(out)
    print('wrote %s: %d bytes' % (dst, len(out)))


if __name__ == '__main__':
    main(sys.argv[1], sys.argv[2])
