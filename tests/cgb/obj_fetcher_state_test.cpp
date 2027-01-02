#include "ppu/obj_fetcher.hpp"

#include <array>
#include <cstdlib>
#include <iostream>
#include <span>
#include <string_view>

using namespace ravenhybride::cgb;

namespace {
using State = std::array<std::uint8_t, ObjFetcher::snapshot_size>;

void check(bool condition, std::string_view message) {
    if (!condition) {
        std::cerr << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}

State snapshot(const ObjFetcher& fetcher) {
    State bytes{};
    check(fetcher.export_state(bytes), "Export OBJ");
    return bytes;
}

ObjFetcher restore(const ObjFetcher& source) {
    ObjFetcher target;
    check(target.import_state(snapshot(source)), "Import OBJ");
    check(snapshot(target) == snapshot(source), "État canonique");
    return target;
}

void same_pop(ObjFetcher& a, ObjFetcher& b) {
    const auto pa = a.pop(), pb = b.pop();
    check(pa.index == pb.index && pa.attributes == pb.attributes &&
          snapshot(a) == snapshot(b), "Ordre FIFO après restauration");
}

void format_and_rejections() {
    ObjFetcher fetcher;
    const auto initial = snapshot(fetcher);
    check(initial.size() == 84 && initial[0] == 1 && initial[7] == 255 &&
          initial[8] == 255 && initial[10] == 255 && initial[14] == 255 &&
          initial[62] == 255, "Format initial");
    fetcher.add({8, 0xffe, 0x28, 39});
    fetcher.start();
    BgFetcher::Vram vram{};
    vram[1][0xffe] = 0x55;
    vram[1][0xfff] = 0xaa;
    for (unsigned i = 0; i < 9; ++i) (void)fetcher.tick(0, 0, 0, false, vram);
    const auto valid = snapshot(fetcher);
    check(valid[1] == 1 && valid[2] == 0 && valid[4] == 4 && valid[5] == 0x55 &&
          valid[7] == 1 && valid[9] == 2 && valid[10] == 8 && valid[11] == 0xfe &&
          valid[12] == 0x0f && valid[13] == 0x28 && valid[14] == 39, "Format intermédiaire");
    std::array<std::uint8_t, 85> extra{};
    extra.fill(0xa5);
    const auto sentinel = extra;
    check(!fetcher.export_state(extra) && !fetcher.export_state(std::span{extra}.first(83)) &&
          !fetcher.export_state({}) && extra == sentinel, "Export taille exacte");
    check(!fetcher.import_state(extra) && !fetcher.import_state(std::span{extra}.first(83)) &&
          !fetcher.import_state({}) && snapshot(fetcher) == valid, "Import taille exacte");
    for (auto [index, value] : std::array<std::array<std::uint8_t, 2>, 15>{{
        {0, 2}, {1, 11}, {2, 10}, {3, 5}, {3, 1}, {4, 6}, {8, 1}, {9, 4},
        {11, 0xff}, {12, 0x10}, {14, 40}, {15, 0}, {60, 4}, {61, 1}, {62, 0}}}) {
        auto bad = valid;
        bad[index] = value;
        check(!fetcher.import_state(bad) && snapshot(fetcher) == valid, "Rejet atomique");
    }
    auto restored = restore(fetcher);
    vram[1][0xffe] = 0; // Le plan bas capturé avant la sauvegarde ne doit pas être relu.
    for (unsigned i = 0; i < 2; ++i)
        check(fetcher.tick(0, 0, 0, false, vram) == restored.tick(0, 0, 0, false, vram),
              "Reprise du fetch");
    const auto ready = snapshot(restored);
    check(ready[2] == 1 && ready[4] == 6 && ready[6] == 0xaa &&
          ready[60] == 1 && ready[61] == 0x28 && ready[62] == 39, "Plans et priorité");
    for (unsigned i = 0; i < 8; ++i) same_pop(fetcher, restored);
}

void dma_word_latch(bool tall) {
    ObjFetcher a;
    const unsigned size = tall ? 16u : 8u;
    a.add({8, 0x20 + (size - 3) * 2, 0x40, 4}); // Ligne brute 2, retournée initialement.
    a.start();
    BgFetcher::Vram vram{};
    const unsigned tile = tall ? 0xfeu : 0xffu;
    vram[1][tile * 16 + 4] = 0x01;
    std::optional<std::uint16_t> word = 0x29ff; // Banque 1, flip X, palette 1, sans flip Y.
    for (unsigned dot = 0; dot < 5; ++dot)
        check(a.tick(0, 0, 0, false, vram, word, tall) == ObjFetcher::BusUse::align,
              "Alignement OBJ inchangé par DMA");
    check(a.tick(0, 0, 0, false, vram, word, tall) == ObjFetcher::BusUse::fetch,
          "Capture du mot au premier dot de fetch");
    auto b = restore(a);
    word.reset(); // Port libéré après capture.
    for (unsigned dot = 1; dot < 6; ++dot)
        check(a.tick(0, 0, 0, false, vram, word, tall) ==
              b.tick(0, 0, 0, false, vram, word, tall), "Reprise du mot DMA capturé");
    const auto pixel = a.pop();
    const auto restored = b.pop();
    check(pixel.index == 1 && pixel.attributes == 0x29 &&
          restored.index == pixel.index && restored.attributes == pixel.attributes &&
          snapshot(a) == snapshot(b), "Tuile, banque, flips, palette et état OBJ capturés");
    for (unsigned x = 1; x < 8; ++x) check(a.pop().index == 0, "Flip horizontal DMA");
}

void overlap_and_ring() {
    ObjFetcher a;
    a.add({10, 0x10, 0x03, 1});
    a.add({8, 0, 0x02, 5});
    a.start();
    BgFetcher::Vram vram{};
    vram[0][0] = 0xff;
    vram[0][0x11] = 0x7f;
    for (unsigned i = 0; i < 11; ++i) (void)a.tick(0, 0, 0, false, vram);
    (void)a.pop();
    (void)a.pop();
    auto b = restore(a);
    for (unsigned i = 0; i < 6; ++i) {
        check(a.tick(2, 0, 0, false, vram) == b.tick(2, 0, 0, false, vram),
              "Arbitrage même tuile");
        check(snapshot(a) == snapshot(b), "État des fetchs superposés");
    }
    const auto pixels = snapshot(b);
    check(pixels[60] == 1 && pixels[62] == 5 && pixels[63] == 2 &&
          pixels[65] == 1 && pixels[81] == 2 && pixels[83] == 1, "Priorité OAM et transparence");
    for (unsigned i = 0; i < 8; ++i) same_pop(a, b);
}

void selection_and_restart() {
    ObjFetcher a;
    a.add({8, 0, 0, 0});
    a.add({10, 0, 0, 1});
    a.start();
    BgFetcher::Vram vram{};
    for (unsigned i = 0; i < 11; ++i) (void)a.tick(0, 0, 0, false, vram);
    (void)a.tick(2, 0, 0, false, vram);
    a.reset_line();
    check(snapshot(a)[1] == 0 && snapshot(a)[2] == 1 && snapshot(a)[9] == 2,
          "Sélection réinitialisée pendant un fetch");
    auto b = restore(a);
    for (unsigned i = 0; i < 10; ++i) {
        const ObjFetcher::Row row{255u - i * 19u, i * 16u, i, i};
        a.add(row);
        b.add(row);
        check(snapshot(a) == snapshot(b), "Préserver l'ordre de recherche OAM");
    }
    check(snapshot(a)[1] == 10 && snapshot(a)[10] == 255, "Dix lignes dont X=255");
    a.start();
    b.start();
    check(snapshot(a) == snapshot(b), "Tri à la frontière de dessin");
}

void checkpoint_each_dot() {
    ObjFetcher a;
    a.add({0, 0, 0, 0});
    a.add({8, 0x10, 0x20, 2});
    a.add({14, 0x20, 8, 1});
    a.start();
    BgFetcher::Vram vram{};
    vram[0][0x10] = 0x3f;
    vram[1][0x20] = 0xee;
    vram[1][0x21] = 0x90;
    unsigned x = 0;
    for (unsigned dot = 0; dot < 80; ++dot) {
        auto b = restore(a);
        const auto use = a.tick(x, dot & 7u, 9, dot >= 20, vram);
        check(use == b.tick(x, dot & 7u, 9, dot >= 20, vram) &&
              snapshot(a) == snapshot(b), "Arbitrage au dot près");
        if (use == ObjFetcher::BusUse::idle) {
            same_pop(a, b);
            ++x;
        }
    }
}

} // namespace

int main() {
    format_and_rejections();
    dma_word_latch(false);
    dma_word_latch(true);
    overlap_and_ring();
    selection_and_restart();
    checkpoint_each_dot();
}
