#pragma once

#include <string>

namespace files {
void writeLater(std::string path, std::string data);

void flush();
}
