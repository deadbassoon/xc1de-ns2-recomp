// SPDX-License-Identifier: GPL-3.0-or-later
// Film debugging switches (diagnostic keys), and the one picture dump writer.
#pragma once

#include <cstdint>
#include <cstdio>
#include <string>

#include "nxrt/config.h"
#include "nxrt/log.h"

namespace nxrt::media {

// [media] film_trace: the first nn::codec calls (video_codec.cpp) and movie::AudioDecoder calls (movie_adec.cpp) in order.
inline bool film_trace_on() {
    static const bool on = config_get_bool("media", "film_trace", false);
    return on;
}

// [media] film_dump = <path>: the first decoded picture goes to <path> (video_ffmpeg.cpp), the first one copied into the guest's
// frame buffer to <path>.guest (movie_vdec.cpp). Empty: no dump.
inline const std::string& film_dump_path() {
    static const std::string path = config_get_str("media", "film_dump", "");
    return path;
}

// Writes one picture dump: width and height as two uint32, then what `planes(FILE*)` writes. False when the file cannot be opened.
template <class Planes>
bool film_dump_write(const std::string& path, uint32_t w, uint32_t h, Planes&& planes) {
    std::FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) {
        NXLOG_W("media", "film dump: cannot write %s", path.c_str());
        return false;
    }
    const uint32_t head[2] = {w, h};
    std::fwrite(head, sizeof head, 1, f);
    planes(f);
    std::fclose(f);
    return true;
}

}  // namespace nxrt::media
