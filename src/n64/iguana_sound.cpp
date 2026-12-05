// SPDX-License-Identifier: MIT

#include "ultralib/n64/iguana_sound.h"

#include <bit>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "xsflib/binary.h"
#include "xsflib/bytes.h"

namespace ultralib::n64
{

namespace
{

constexpr std::size_t kWordSize = 4;
constexpr std::size_t kRecordSize = 8;

// The sound file's sections, and the sections of each item.
constexpr std::size_t kSoundFileSections = 2;
constexpr std::size_t kItemSections = 2;

// The section of numbers: an unread word, the count, then the numbers.
constexpr std::size_t kNumbersHeaderSize = 8;

} // namespace

std::vector<std::span<const uint8_t>> ReadIguanaContainer(std::span<const uint8_t> data)
{
    const xsflib::Reader reader(data, true);
    const std::size_t count = reader.U32(0);
    if (count > data.size() / kWordSize)
    {
        throw xsflib::FormatError("a container counts " + std::to_string(count) +
                                  " sections, more than its size allows");
    }

    reader.Sub(0, (count + 2) * kWordSize);

    std::vector<std::span<const uint8_t>> sections;
    sections.reserve(count);
    for (std::size_t i = 0; i < count; i++)
    {
        const uint32_t start = reader.U32((i + 1) * kWordSize);
        const uint32_t end = reader.U32((i + 2) * kWordSize);
        if (end < start)
        {
            throw xsflib::FormatError("section " + std::to_string(i) + " of a container ends before it starts");
        }

        sections.push_back(reader.Sub(start, end - start));
    }

    return sections;
}

std::vector<IguanaSoundItem> ReadIguanaSoundFile(std::span<const uint8_t> data)
{
    const std::vector<std::span<const uint8_t>> sections = ReadIguanaContainer(data);
    if (sections.size() != kSoundFileSections)
    {
        throw xsflib::FormatError("a sound file has " + std::to_string(sections.size()) + " sections, not two");
    }

    const xsflib::Reader numbers(sections[0], true);
    const std::size_t count = numbers.U32(kWordSize);
    numbers.Sub(0, kNumbersHeaderSize + count * kWordSize);
    const std::vector<std::span<const uint8_t>> parts = ReadIguanaContainer(sections[1]);
    if (parts.size() != count * kItemSections)
    {
        throw xsflib::FormatError("a sound file numbers " + std::to_string(count) + " items and has " +
                                  std::to_string(parts.size()) + " sections of items");
    }

    std::vector<IguanaSoundItem> items;
    items.reserve(count);
    for (std::size_t i = 0; i < count; i++)
    {
        const std::span<const uint8_t> record = parts[i * kItemSections];
        if (record.size() != kRecordSize)
        {
            throw xsflib::FormatError("item " + std::to_string(i) + " of a sound file has a record of " +
                                      std::to_string(record.size()) + " bytes");
        }

        IguanaSoundItem item;
        item.number = numbers.U32(kNumbersHeaderSize + i * kWordSize);
        item.volume = static_cast<int32_t>(xsflib::LoadBe32(record.data()));
        item.fade_seconds = std::bit_cast<float>(static_cast<uint32_t>(xsflib::LoadBe16(record.data() + 4)) << 16);
        item.data = parts[i * kItemSections + 1];
        items.push_back(item);
    }

    return items;
}

int16_t IguanaMusicVolume(int32_t volume, uint16_t setting)
{
    constexpr float kSettingScale = 1.0F / 256.0F;
    constexpr float kPercent = 0.01F;
    constexpr float kFullVolume = 32767.0F;

    const float setting_scale = static_cast<float>(setting) * kSettingScale;
    const float volume_scale = setting_scale * kPercent;
    const float level = static_cast<float>(volume) * volume_scale;

    return static_cast<int16_t>(static_cast<int32_t>(level * kFullVolume));
}

} // namespace ultralib::n64
