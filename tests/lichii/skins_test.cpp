// SPDX-License-Identifier: GPL-3.0-or-later
// design-custom-models-0145 phase 1: the custom model value on MOD_DATA coop/skin (lichii/hook/coop_skins.h), the
// pack's list of installed models, and the planner's order skin > character > colour > Link.
#include <doctest/doctest.h>

#include <string>
#include <vector>

#include "coop_puppet.h"
#include "coop_skins.h"

namespace {
CoopSkins::Hash H(std::uint8_t b) {
    CoopSkins::Hash h{};
    h.fill(b);
    return h;
}
std::string Hex(std::uint8_t b) {
    static constexpr char kHex[] = "0123456789abcdef";
    std::string s;
    for (int i = 0; i < 32; ++i) {
        s.push_back(kHex[b >> 4]);
        s.push_back(kHex[b & 15]);
    }
    return s;
}
}  // namespace

TEST_CASE("custom models: the coop/skin value, written and read") {
    const CoopSkins::Value v{CoopSkins::kAdult | CoopSkins::kChild, H(0xAB), "SSLink"};
    const auto b = CoopSkins::Encode(v);
    REQUIRE(b.size() == 35 + 6);
    CHECK(b.size() <= 64);   // (MOD_DATA's limit)
    CHECK(b[0] == 1);
    CHECK(b[1] == 3);
    CHECK(b[34] == 6);
    CHECK(CoopSkins::Decode(b) == v);
    // The longest id: 55 bytes.
    CHECK(CoopSkins::Encode({2, H(1), std::string(20, 'a')}).size() == 55);
    SUBCASE("a bad value is dropped (a lying or newer client)") {
        auto bad = b;
        bad[0] = 2;   // another format
        CHECK_FALSE(CoopSkins::Decode(bad));
        bad = b;
        bad[1] = 0;   // no age
        CHECK_FALSE(CoopSkins::Decode(bad));
        bad = b;
        bad[1] = 4;
        CHECK_FALSE(CoopSkins::Decode(bad));
        bad = b;
        bad.pop_back();   // cut short
        CHECK_FALSE(CoopSkins::Decode(bad));
        bad = b;
        bad.push_back('x');   // longer than its id
        CHECK_FALSE(CoopSkins::Decode(bad));
        bad = b;
        bad.back() = '/';   // an id is letters and digits only (never a path)
        CHECK_FALSE(CoopSkins::Decode(bad));
        CHECK_FALSE(CoopSkins::Decode(std::vector<std::uint8_t>{}));
    }
    CHECK(CoopSkins::Encode({3, H(1), "bad id"}).empty());
    CHECK(CoopSkins::Encode({0, H(1), "Ok"}).empty());
}

TEST_CASE("custom models: the pack's installed models from coop_puppet.json") {
    const std::string manifest =
        R"({"actors": [{"actor": "CoopPuppet_Adult", "skin": null}], "test_skin": null, "skins": [)"
        R"({"id": "SS", "variants": ["Child", "Adult"], "models": {"Adult": "CoopSkin_SS_Adult"},)"
        R"( "actors": {"Child": "CoopPuppet_Child_Skin_SS", "Adult": "CoopPuppet_Adult_Skin_SS"}, "as": {"Adult": null},)"
        R"( "gear": {}, "self_files": {"Pack/Actor/Player_Adult.pack.zs": "coop_skin_self/SS/Player_Adult.pack.zs"},)"
        R"( "files": ["Tex/a \"b\".bntx.zs"], "sha256": ")" + Hex(0x11) + R"(", "renamed": {}, "form": "model"},)"
        R"( {"id": "Kid", "actors": {"Child": "CoopPuppet_Child_Skin_Kid"}, "sha256": ")" + Hex(0x22) + R"("},)"
        R"( {"id": "NoHash", "actors": {"Adult": "CoopPuppet_Adult_Skin_NoHash"}, "sha256": "zz"}],)"
        R"( "models_key": "k", "tunics": {"Red": ["x"]}})";
    const auto skins = CoopSkins::PackSkins(manifest);
    REQUIRE(skins.size() == 2);
    CHECK(skins[0] == CoopSkins::PackSkin{"SS", H(0x11), "CoopPuppet_Child_Skin_SS", "CoopPuppet_Adult_Skin_SS"});
    CHECK(skins[1] == CoopSkins::PackSkin{"Kid", H(0x22), "CoopPuppet_Child_Skin_Kid", ""});
    CHECK(CoopSkins::PackSkins(R"({"skins": []})").empty());
    CHECK(CoopSkins::PackSkins(R"({"actors": []})").empty());   // a pack before them
    CHECK(CoopSkins::PackSkins("not json").empty());
    SUBCASE("our own value: the model we wear, by id (case-blind), with the ages it has") {
        const auto own = CoopSkins::Own(skins, "ss");
        REQUIRE(own);
        CHECK(*own == CoopSkins::Value{3, H(0x11), "SS"});
        CHECK(CoopSkins::Own(skins, "Kid")->ages == CoopSkins::kChild);
        CHECK_FALSE(CoopSkins::Own(skins, "Gone"));   // left out at pack time
    }
    SUBCASE("what a viewer shows: its own skin of the same hash, at an age the model has") {
        CHECK(CoopSkins::ActorFor(skins, {3, H(0x11), "SS"}, true) == "CoopPuppet_Adult_Skin_SS");
        CHECK(CoopSkins::ActorFor(skins, {3, H(0x11), "Whatever"}, false) == "CoopPuppet_Child_Skin_SS");  // by hash
        CHECK(CoopSkins::ActorFor(skins, {3, H(0x33), "SS"}, true).empty());   // another version: not installed here
        CHECK(CoopSkins::ActorFor(skins, {1, H(0x11), "SS"}, true).empty());   // the wearer's model has no adult
        CHECK(CoopSkins::ActorFor(skins, {3, H(0x22), "Kid"}, true).empty());  // this pack's has no adult
    }
}

TEST_CASE("custom models: the planner shows a skin before a character, a colour and the real Player") {
    CoopPuppet::PlannerSettings s;
    s.native_player = true;
    s.character_files = {{7, 5}};
    s.character_actors = {"CoopPuppet_Adult_C005", "CoopPuppet_Child_C005"};
    s.skins = {{"SS", H(0x11), "CoopPuppet_Child_Skin_SS", "CoopPuppet_Adult_Skin_SS"}};
    using CoopPuppet::Planner;
    const std::optional<CoopSkins::Value> ss = CoopSkins::Value{3, H(0x11), "SS"};
    CHECK(Planner(s).ActorFor(true, 0xFF0000u, 7, std::nullopt, true, false, ss) == "CoopPuppet_Adult_Skin_SS");
    CHECK(Planner(s).ActorFor(false, std::nullopt, 0, std::nullopt, true, false, ss) == "CoopPuppet_Child_Skin_SS");
    // Not installed here (another hash): exactly what it would be without the model.
    const std::optional<CoopSkins::Value> other = CoopSkins::Value{3, H(0x99), "SS"};
    CHECK(Planner(s).ActorFor(true, std::nullopt, 7, std::nullopt, true, false, other) ==
          Planner(s).ActorFor(true, std::nullopt, 7, std::nullopt, true, false));
    CHECK(Planner(s).ActorFor(true, std::nullopt, 0, std::nullopt, true, false, other) == "CoopNative_Adult");
    SUBCASE("guards: the skin's quiet copy") {
        s.quiet_everywhere = true;
        CHECK(Planner(s).ActorFor(true, std::nullopt, 0, std::nullopt, true, false, ss) ==
              "CoopPuppet_AdultQuiet_Skin_SS");
    }
    SUBCASE("its create was refused here (the failed list): the puppet it would be without the model") {
        Planner p(s);
        p.SetFailedTunics({"CoopPuppet_Adult_Skin_SS"});
        CHECK(p.ActorFor(true, std::nullopt, 0, std::nullopt, true, false, ss) == "CoopNative_Adult");
        CHECK(p.ActorFor(false, std::nullopt, 0, std::nullopt, true, false, ss) == "CoopPuppet_Child_Skin_SS");
    }
    SUBCASE("no models in this pack (none installed, or LICHII_COOP_SKINS=0): as before") {
        s.skins.clear();
        CHECK(Planner(s).ActorFor(true, std::nullopt, 7, std::nullopt, true, false, ss) == "CoopPuppet_Adult_C005");
        CHECK(Planner(s).ActorFor(true, std::nullopt, 0, std::nullopt, true, false, ss) == "CoopNative_Adult");
    }
}
