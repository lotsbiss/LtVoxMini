#pragma once
// Portable WebAssembly reference, voice 02, 24 kHz signed 16-bit LE PCM.
struct Fixture {
    const char *text;
    size_t count;
    uint32_t crc;
};

#ifdef LTVOX_MINI_MIDPOINT
// Default interpolation with the per-voice midpoint model.
static const Fixture fixtures[] = {
    {"你好，Hello.", 26880, 0x3b15aafcu},
    {"重庆银行的行长说，Please check the USB cable，然后重新启动系统。", 115968, 0xb7872adbu},
    {"西施细细地说，四是四，十是十。She sells seashells.", 99840, 0x825e4fc7u},
    {"好。", 9728, 0x5fe48793u},
    {"AMD", 17152, 0x136b6301u},
    {"我用AMD处理器。", 39936, 0xf3a2570fu},
    {"AMD Ryzen 和 NVIDIA GeForce。", 60672, 0xbde3abf3u},
    {"请联系单老师，手机号是 13800138000。", 111104, 0xf855169eu},
    {"我一直没收到银行的短信，你再帮我看看。", 70400, 0x414ed9f8u},
    {"曾国强先生和仇经理正在重庆银行等你。", 70400, 0xb28a2d90u},
    {"电话号码是86 186　9378　2266，对吗？", 99328, 0xe7aa1510u},
    {"电话号码是+86 186　9378　2266，对吗？", 102912, 0xc6fdff1du},
    {"想让音调低一些，就把旋钮往左调一点儿。", 75776, 0x87a8f39du},
    {"她坐在那儿给女儿读故事。你在这儿等我一会儿。", 72192, 0xef072720u},
};

static const Fixture speakers[] = {
    {"好。", 10496, 0xa3d36472u},
    {"好。", 9728, 0x5fe48793u},
    {"好。", 11776, 0x846420e3u},
};
constexpr uint32_t slow_crc=0xd3e7393cu, fast_crc=0x462b0a0bu;
static const Fixture endings[] = {
    {"这次，三条声线加起来，一共只占103KiB左右。", 120320, 0xe6e889d3u},
    {"这次，三条声线加起来，一共只占一百零三 K 左右。", 109056, 0xef3a353cu},
    {"左右。", 15616, 0xd322e0b9u},
};

#else
// Linear interpolation without midpoint refinement.
static const Fixture fixtures[] = {
    {"你好，Hello.", 26880, 0x7f653718u},
    {"重庆银行的行长说，Please check the USB cable，然后重新启动系统。", 115968, 0xc119d303u},
    {"西施细细地说，四是四，十是十。She sells seashells.", 99840, 0xccbdb7a5u},
    {"好。", 9728, 0xb922c7e6u},
    {"AMD", 17152, 0xd9de7558u},
    {"我用AMD处理器。", 39936, 0x7acad564u},
    {"AMD Ryzen 和 NVIDIA GeForce。", 60672, 0xfc6d6cdcu},
    {"请联系单老师，手机号是 13800138000。", 111104, 0x80211520u},
    {"我一直没收到银行的短信，你再帮我看看。", 70400, 0x1865b098u},
    {"曾国强先生和仇经理正在重庆银行等你。", 70400, 0x9ba2a309u},
    {"电话号码是86 186　9378　2266，对吗？", 99328, 0xa35f409du},
    {"电话号码是+86 186　9378　2266，对吗？", 102912, 0x5723f831u},
    {"想让音调低一些，就把旋钮往左调一点儿。", 75776, 0x7bbc6b00u},
    {"她坐在那儿给女儿读故事。你在这儿等我一会儿。", 72192, 0x773fb2deu},
};

static const Fixture speakers[] = {
    {"好。", 10496, 0x36ecd01du},
    {"好。", 9728, 0xb922c7e6u},
    {"好。", 11776, 0xa70f601du},
};
constexpr uint32_t slow_crc=0xb08e5662u, fast_crc=0x64c3923bu;
static const Fixture endings[] = {
    {"这次，三条声线加起来，一共只占103KiB左右。", 120320, 0x2b16a424u},
    {"这次，三条声线加起来，一共只占一百零三 K 左右。", 109056, 0x8f2d516du},
    {"左右。", 15616, 0x09b341e5u},
};
#endif
