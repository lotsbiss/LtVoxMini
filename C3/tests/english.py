"""Check the actual C3 host frontend's raw symbols (run tools/host.cmd first)."""
import ctypes as ct
from pathlib import Path
import sys

root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root / 'tools'))
from host import Reference
from common_en import read_words

symbols = ("B CH D DH F G HH JH K L M N NG P R S SH T TH V W Y Z ZH "
           "AA AE AH AO AW AY EH ER EY IH IY OW OY UH UW AX XR").split()


def label(raw):
    if raw < 504 or raw >= 752:
        return '|' if raw == 3 else str(raw)
    i, stress = divmod(raw - 504, 6)
    return symbols[i] + ('120'[stress-1] if 1 <= stress <= 3 else '')


class Probe:
    def __init__(self):
        self.ref = Reference()
        self.buf = (ct.c_uint16 * 384)()

    def raw(self, text):
        n = self.ref.dll.encode_raw(text.encode(), self.buf, len(self.buf))
        if n < 3 or self.buf[0] != 1 or self.buf[n-1] != 2:
            raise ValueError((text, n))
        return self.buf[1:n-1]

    def phones(self, text):
        return ' '.join(map(label, self.raw(text)))


def verify():
    p = Probe()
    n = 0
    # Only accept the current model layout and a complete payload.
    v = p.ref.model
    voices = p.ref.voices
    # Reject corrupt data and structurally invalid headers with a valid payload CRC.
    from zlib import crc32
    def with_payload(index, value):
        b = bytearray(v)
        b[index] = value
        b[16:20] = crc32(b[20:]).to_bytes(4, 'little')
        return bytes(b)
    for invalid in (b'xxxx'+v[4:], v[:14]+b'\x01'+v[15:], v[:-1], v[:-1]+bytes([v[-1]^1]),
                    with_payload(20, 0), with_payload(28, 0), with_payload(405, 255)):
        assert p.ref.dll.openmini(invalid, len(invalid), voices, len(voices)) == -1
        n += 1
    assert p.ref.dll.openmini(v, len(v), voices, len(voices)) == 0

    def same(a, b):
        nonlocal n
        assert p.raw(a) == p.raw(b), (a, b, p.phones(a), p.phones(b))
        n += 1

    for name in 'AMD IBM HP MSI RTX GTX CPU GPU USB LG TSMC HTTPS'.split():
        spelling = ' '.join(name)
        for form in (name, name.lower(), name.title()):
            same(form, spelling)
    for text in ('ＡＭＤ', 'ａｍｄ', 'A.M.D.', '[*us]AMD', '[*zh]amd'):
        same(text, 'A M D')
    for a, b in (
        ('测试ＡＭＤ显卡。', '测试A M D显卡。'),
        ('AMD64', 'A M D64'),
        ('AMD Ryzen 9 7950X3D', 'A M D Ryzen 9 7950X3D'),
        ('AMD的CPU搭配NVIDIA的GPU', 'A M D的C P U搭配NVIDIA的G P U'),
        ("AMD’s", "AMD's"),
        ('[*us]AMD [*en]32', '[*us]A M D [*en]32'),
        ('[*zh]AMD [*cn]32', '[*zh]A M D [*cn]32'),
        ('AMD [*num]0032', 'A M D [*num]0032'),
        ('Amd银[*py=hang2]行', 'A M D银[*py=hang2]行'),
        ('The battery is 19 percent.', 'The battery is nineteen percent.'),
        ('The battery is 19 percent.', '[*us]The battery is 19 percent.'),
        ('[*zh]The battery is 19 percent.', 'The battery is 十九 percent.'),
        ('[*en]19', 'nineteen'),
        ('RTX4060', 'R T X forty sixty'),
        ('CPUs', "CPU's"),
        ('GPUs', "GPU's"),
        ('Zelvona', 'zelvona'),
        # The embedding sequence retains boundaries. In synthesis, only
        # automatically inserted mobile joins have zero predicted duration.
        ('13800138000', '幺三八、零、零幺三、八零、零、零。'),
        ('手机号是13800138000。', '手机号是138-0013-8000。'),
        ('手机号是13800138000。', '手机号是 138 0013 8000。'),
        ("It isn't a telescope.", 'It isn’t a telescope.'),
        ('OpenGL', 'open G L'),
        ('LtVoxMini', 'LtVox Mini'),
        ('Mini', 'mini'),
    ):
        same(a, b)
    for name in ('NVIDIA', 'Intel', 'Apple', 'Microsoft', 'Google', 'Sony', 'ASUS',
                 'Lenovo', 'Qualcomm', 'Ryzen', 'Dell', 'Samsung', 'GeForce'):
        same(name.lower(), name.upper())
        same(name, name.lower())
        assert p.raw(name) != p.raw(' '.join(name.upper())), name
        n += 1
    for name in ('Intel', 'NVIDIA', 'ASUS', 'Sony', 'AMD', 'Lenovo'):
        prefix = p.raw(name)
        assert p.raw(name + '12345X')[:len(prefix)] == prefix, name
        n += 1
    # The generator reads the same entries but the checks include the entire
    # C normalizer, dispatch, phoneme packing and embedding lookup path.
    for line in (root/'tools/technical_en.tsv').read_text('utf-8-sig').splitlines():
        fields = line.split('#', 1)[0].split()
        if not fields:
            continue
        key, *seq = fields
        word = key.upper() if len(key) == 1 else key
        assert p.phones(word).split() == seq, (word, seq, p.phones(word))
        n += 1
    # All normalized units, function words and numerals, including entries
    # omitted from the compact lookup when the predictor agrees exactly.
    for table in ('required_en.tsv', 'device_en.tsv'):
        for word, seq in read_words(root/'tools'/table).items():
            assert p.raw(word) == [500 + i for i in seq], (word, p.phones(word))
            n += 1
    for spelling in ('Wi-Fi', 'wi-fi', 'WI-FI', 'Wi Fi', 'Wi‑Fi', 'Wi‐Fi', 'Wi–Fi', 'Wi—Fi',
                     'Wi−Fi', 'Wi－Fi', 'Ｗｉ－Ｆｉ'):
        same(spelling, 'WiFi')
    same('请连接 Wi-Fi，然后打开 Bluetooth。', '请连接 WiFi，然后打开 Bluetooth。')
    same('The Wi-Fi device is ready.', 'The WiFi device is ready.')
    for word in ('can', 'it', 'us', 'arm', 'is'):
        assert p.raw(word) != p.raw(word.upper()), word
        n += 1
    for text, expected in {
        'AMD': 'EY1 EH1 M D IY0',
        'IBM': 'AY1 B IY0 EH1 M',
        'HP': 'EY1 CH P IY0',
        'NVIDIA': 'EH0 N V IH1 D IY0 AX0',
        'Apple': 'AE1 P AX0 L',
        'Intel': 'IH1 N T EH2 L',
        'Microsoft': 'M AY1 K R OW0 S AO2 F T',
        'Google': 'G UW1 G AX0 L',
        'Dell': 'D EH1 L',
        'Mini': 'M IH1 N IY0',
        'LtVoxMini': 'EH1 L T IY0 V AA1 K S M IH1 N IY0',
        'I am': 'AY1 AE1 M',
        'the': 'DH AX0',
        'two': 'T UW1',
        'four': 'F AO1 R',
        'twelve': 'T W EH1 L V',
        'could': 'K UH1 D',
        'should': 'SH UH1 D',
        'this': 'DH IH1 S',
        'good morning': 'G UH1 D M AO1 R N IH0 NG',
        'Hello world': 'HH AX0 L OW1 W ER1 L D',
        'can': 'K AE1 N',
        'us': 'AH1 S',
        'please read the file': 'P L IY1 Z R IY1 D DH AX0 F AY1 L',
    }.items():
        assert p.phones(text) == expected, (text, expected, p.phones(text))
        n += 1
    # Upper bound, malformed text and a plausible out-of-dictionary word.
    assert p.phones('zelvona') and len(p.raw('ba' * 48)) <= 192
    try:
        p.raw('ba' * 48 + 'a')
    except ValueError as ex:
        assert ex.args[0][1] == -3
    else:
        raise AssertionError('Expected a length error for a 97-byte word')
    n += 3
    for name, suffix in (('AMD', ' Z'), ('HP', ' Z'), ('GPU', ' Z'),
                         ('Apple', ' Z'), ('Intel', ' Z'), ('NVIDIA', ' Z')):
        assert p.phones(name + "'s") == p.phones(name) + suffix, name
        n += 1
    print('PASS', n, 'frontend checks')


if __name__ == '__main__':
    verify()
