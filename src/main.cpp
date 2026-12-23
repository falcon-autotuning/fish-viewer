#include "fish_viewer/Server.hpp"

#include <H5Cpp.h>
#include <exception>
#include <iostream>

int main() {
  try {
    H5::Exception::dontPrint();
    fish_viewer::Server server("127.0.0.1", 5002);

    server.run();

    return 0;

  } catch (const std::exception &e) {
    std::cerr << "Fish viewer backend failed: " << e.what() << std::endl;

    return 1;
  }
}
