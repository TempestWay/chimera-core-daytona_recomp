#include "launcher/sha1.h"
#include "build/expected.h"
extern "C" int verify_xex(const uint8_t *bytes, size_t size) {
    auto digest = daytona::launcher::Sha1::Of(bytes,size);
    return !memcmp(digest.data(),expected,sizeof expected);
}
