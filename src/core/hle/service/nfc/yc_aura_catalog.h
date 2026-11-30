// Copyright 2026 Azahar Emulator Project
// Licensed under GPLv2 or any later version
#pragma once

#include <array>
#include <string_view>
#include "common/common_types.h"

namespace Service::NFC {

// YWB2 Japanese master numbers, independently matched to the owner's Phase 16 TSV.
// Phase 23 matched numbers 1..96 to YW3; the final name uses a different ID there.
// Catalog membership does not establish NFC unlock eligibility.
inline constexpr std::array<std::u8string_view, 97> ywb2_aura_names{
    u8"しゃくねつ", // 1
    u8"極・しゃくねつ", // 2
    u8"あらなみ", // 3
    u8"極・あらなみ", // 4
    u8"いなずま", // 5
    u8"極・いなずま", // 6
    u8"つむじかぜ", // 7
    u8"極・つむじかぜ", // 8
    u8"すなあらし", // 9
    u8"極・すなあらし", // 10
    u8"えんま", // 11
    u8"極・えんま", // 12
    u8"ふぶき", // 13
    u8"極・ふぶき", // 14
    u8"おうごん", // 15
    u8"極・おうごん", // 16
    u8"げっこう", // 17
    u8"極・げっこう", // 18
    u8"ひかり", // 19
    u8"極・ひかり", // 20
    u8"やみ", // 21
    u8"極・やみ", // 22
    u8"ゴッド", // 23
    u8"極・ゴッド", // 24
    u8"サタン", // 25
    u8"極・サタン", // 26
    u8"すし", // 27
    u8"特上・すし", // 28
    u8"てんぷら", // 29
    u8"特上・てんぷら", // 30
    u8"いたずら", // 31
    u8"極・いたずら", // 32
    u8"やまびこ", // 33
    u8"極・やまびこ", // 34
    u8"おまつり", // 35
    u8"極・おまつり", // 36
    u8"けあな", // 37
    u8"極・けあな", // 38
    u8"だいきち", // 39
    u8"極・だいきち", // 40
    u8"スマイル", // 41
    u8"極・スマイル", // 42
    u8"うきうき", // 43
    u8"極・うきうき", // 44
    u8"くちぶえ", // 45
    u8"極・くちぶえ", // 46
    u8"ひほう", // 47
    u8"極・ひほう", // 48
    u8"おたから", // 49
    u8"神えんま", // 50
    u8"ひのとり", // 51
    u8"くれくれ", // 52
    u8"ぼける", // 53
    u8"エルドラド", // 54
    u8"ナルシスト", // 55
    u8"マダム", // 56
    u8"ストーン", // 57
    u8"だいひほう", // 58
    u8"ドエス", // 59
    u8"おおざっぱ", // 60
    u8"あまてらす", // 61
    u8"アンコール", // 62
    u8"でんせつ", // 63
    u8"メリケン", // 64
    u8"ミステリー", // 65
    u8"クリスタル", // 66
    u8"ぼうけん", // 67
    u8"ガンマン", // 68
    u8"けんごう", // 69
    u8"ねらいうち", // 70
    u8"ゆうき", // 71
    u8"シャドウ", // 72
    u8"ささやか", // 73
    u8"よくばり", // 74
    u8"こううん", // 75
    u8"ハンター", // 76
    u8"けんじゃ", // 77
    u8"ゆうしゃ", // 78
    u8"やまだ", // 79
    u8"おなら", // 80
    u8"のろい", // 81
    u8"てんくう", // 82
    u8"きせき", // 83
    u8"だいち", // 84
    u8"いさまし", // 85
    u8"ふしぎ", // 86
    u8"ごーけつ", // 87
    u8"ぷりちー", // 88
    u8"ぽかぽか", // 89
    u8"うすらかげ", // 90
    u8"ぶきみー", // 91
    u8"にょろろん", // 92
    u8"ちから", // 93
    u8"ちえ", // 94
    u8"めでたい", // 95
    u8"へいぼん", // 96
    u8"ふういん", // 97
};

constexpr std::u8string_view Ywb2AuraName(u16 number) {
    return number > 0 && number <= ywb2_aura_names.size() ? ywb2_aura_names[number - 1]
                                                          : std::u8string_view{};
}

// Use a stable one-based catalog index, not a raw payload number, for UI selection.
constexpr u16 AuraNumberForCatalogIndex(u16 index, bool yw3) {
    if (index == 0 || index > ywb2_aura_names.size()) {
        return 0;
    }
    return yw3 && index == 97 ? 999 : index;
}

constexpr std::u8string_view Yw3AuraName(u16 number) {
    return number == 999 ? Ywb2AuraName(97)
                        : number <= 96 ? Ywb2AuraName(number) : std::u8string_view{};
}

constexpr bool IsYw3AuraUnlockVerified(u16 number) {
    // Only Sukiyaki has been exercised at runtime.
    return number == 82;
}

constexpr bool IsYwb2AuraUnlockVerified(u16 number) {
    return number == 67 || number == 72 || number == 82 || number == 84;
}

// Four names are absent from the public 93-entry T Yo-ki list; Shadow is now verified.
constexpr bool IsYwb2AuraOutsidePublicList(u16 number) {
    return number == 24 || number == 58 || number == 65 || number == 72;
}

} // namespace Service::NFC
