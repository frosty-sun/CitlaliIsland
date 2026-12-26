#pragma once

namespace citlali::rt
{
class GameImage;

// Byte signature represented as parallel value/mask arrays. The anchor is
// taken from the longest fully-literal run to avoid checking every offset.
class Signature
{
public:
    explicit Signature(std::string_view text);

    bool valid() const noexcept { return !bytes_.empty(); }
    const void* search(const GameImage& image) const;

private:
    bool matches_at(std::span<const uint8_t> region, std::size_t offset) const noexcept;
    const uint8_t* search_region(std::span<const uint8_t> region) const noexcept;

    std::vector<uint8_t> bytes_;
    std::vector<uint8_t> mask_;
    std::vector<uint8_t> anchor_;
    std::size_t anchor_offset_ = 0;
};

void* follow_relative(const void* instruction, int displacement_offset = 1, int instruction_size = 5);
DWORD read_dword(const void* base, std::ptrdiff_t displacement);
bool looks_like_call(const void* address);
}
