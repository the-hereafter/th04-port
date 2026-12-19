#include "archive.hpp"
#include <string>

// Each import runs in its own short-lived worker. Only the named data files
// leave the worker, never the ZIP, disk image or its filesystem paths.
namespace {
th04::archive::Files output;
std::string error;
}

extern "C" {
const char* import_archive(const uint8_t* bytes, size_t size, int zip) {
    try {
        output = th04::archive::read({bytes, size}, zip != 0);
        return nullptr;
    } catch (const std::exception& e) {
        error = e.what();
        return error.c_str();
    }
}

const char* asset_name(unsigned i) {
    return i < output.size() ? th04::archive::names[i].data() : nullptr;
}

const uint8_t* asset_data(unsigned i) {
    return i < output.size() ? output[i].data() : nullptr;
}

size_t asset_size(unsigned i) {
    return i < output.size() ? output[i].size() : 0;
}
}
