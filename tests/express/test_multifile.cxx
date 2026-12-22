/**
 * PANDA 3D SOFTWARE
 * Copyright (c) Carnegie Mellon University.  All rights reserved.
 *
 * All use of this software is subject to the terms of the revised BSD
 * license.  You should have received a copy of this license along
 * with this source code in a file named "LICENSE."
 *
 * @file test_multifile.cxx
 */

#include "multifile.h"
#include "catch_amalgamated.hpp"

#include <sstream>

namespace {
  class TrackingBuffer : public std::stringbuf {
  public:
    explicit TrackingBuffer(const std::string &contents, bool fail_large_seek = false) :
      std::stringbuf(contents, std::ios::in),
      _fail_large_seek(fail_large_seek) {
    }

    std::streamoff largest_forward_seek = 0;

  protected:
    pos_type seekpos(pos_type pos, std::ios_base::openmode which) override {
      pos_type current = std::stringbuf::seekoff(0, std::ios_base::cur, which);
      std::streamoff distance = pos - current;
      if (distance > largest_forward_seek) {
        largest_forward_seek = distance;
      }
      if (_fail_large_seek && distance > 4096) {
        return pos_type(off_type(-1));
      }
      return std::stringbuf::seekpos(pos, which);
    }

  private:
    bool _fail_large_seek;
  };

  std::string make_interleaved_multifile() {
    std::ostringstream archive(std::ios::out | std::ios::binary);
    std::istringstream first(std::string(256 * 1024, 'x'));
    std::istringstream second("second file");
    Multifile writer;
    REQUIRE(writer.open_write(&archive));
    writer.set_scale_factor(16);
    REQUIRE(writer.add_subfile("first", &first, 0) == "first");
    REQUIRE(writer.flush());
    REQUIRE(writer.add_subfile("second", &second, 0) == "second");
    REQUIRE(writer.flush());
    writer.close();
    return archive.str();
  }
}

TEST_CASE("Multifile seeks over data between index records", "[express]") {
  const std::string prefix = "embedded archive:";
  TrackingBuffer buffer(prefix + make_interleaved_multifile());
  std::istream input(&buffer);
  IStreamWrapper wrapper(&input, false);
  Multifile multifile;

  REQUIRE(multifile.open_read(&wrapper, false, prefix.size()));
  CHECK(buffer.largest_forward_seek > 256 * 1024);
  CHECK(multifile.needs_repack());
  REQUIRE(multifile.get_num_subfiles() == 2);
  std::string content;
  REQUIRE(multifile.read_subfile(multifile.find_subfile("first"), content));
  CHECK(content == std::string(256 * 1024, 'x'));
  REQUIRE(multifile.read_subfile(multifile.find_subfile("second"), content));
  CHECK(content == "second file");
}

TEST_CASE("Multifile reports a failed index seek", "[express]") {
  TrackingBuffer buffer(make_interleaved_multifile(), true);
  std::istream input(&buffer);
  IStreamWrapper wrapper(&input, false);
  Multifile multifile;

  CHECK_FALSE(multifile.open_read(&wrapper));
  CHECK_FALSE(multifile.is_read_valid());
}
