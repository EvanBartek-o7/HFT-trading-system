#pragma once
#ifndef MD_PARSER_HPP
#define MD_PARSER_HPP

#include <vector>
#include <string>
#include <cstdint>

std::vector<uint8_t> hex_to_bytes(const std::string& hex);
uint32_t read_u32(const uint8_t* p);
uint64_t read_u64(const uint8_t* p);

std::string parse_snapshot_hex(const std::string& hex);


#endif // MD_PARSER_HPP
