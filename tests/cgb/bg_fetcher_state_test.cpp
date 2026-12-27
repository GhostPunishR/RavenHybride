#include "ppu/bg_fetcher.hpp"

#include <array>
#include <cstdlib>
#include <iostream>
#include <span>
#include <string_view>

using namespace ravenhybride::cgb;

namespace {
using State = std::array<std::uint8_t,BgFetcher::snapshot_size>;

void check(bool condition, std::string_view message) {
    if (!condition) {
        std::cerr << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}

State snapshot(const BgFetcher& fetcher) {
    State bytes{};
    check(fetcher.export_state(bytes), "Export BG");
    return bytes;
}

void tick(BgFetcher& fetcher,const BgFetcher::Vram& vram,unsigned count=1) {
    for (unsigned i=0;i<count;++i)
        fetcher.tick(vram,0x1800,fetcher.tile_number()*8,0,true);
}

void same_pixel(BgFetcher& a,BgFetcher& b) {
    check(!a.empty() && !b.empty(), "FIFO non vide");
    const auto pa=a.pop(), pb=b.pop();
    check(pa.index==pb.index && pa.attributes==pb.attributes &&
          snapshot(a)==snapshot(b), "Ordre et contenu FIFO");
}

void format_and_rejections() {
    BgFetcher fetcher;
    State initial{};
    initial[0]=1;
    check(snapshot(fetcher)==initial && BgFetcher::snapshot_size==45,"Format initial");
    BgFetcher::Vram vram{};
    vram[0][0x1800]=0x23;
    vram[1][0x1800]=0xab;
    vram[1][0x230]=0x55;
    vram[1][0x231]=0xaa;
    tick(fetcher,vram,6);
    auto valid=snapshot(fetcher);
    check(valid[1]==4 && valid[2]==0 && valid[3]==8 && valid[4]==1 &&
          valid[8]==0x30 && valid[9]==2 && valid[10]==0xab &&
          valid[11]==0x55 && valid[12]==0xaa && valid[13]==1 &&
          valid[14]==0xab && valid[15]==2 && valid[16]==0xab, "Format et pixels inversés");
    std::array<std::uint8_t,46> over{};
    over.fill(0xa5);
    auto under=std::span{over}.first(44);
    const auto sentinel=over;
    check(!fetcher.export_state(over) && !fetcher.export_state(under) &&
          !fetcher.export_state({}) && over==sentinel &&
          !fetcher.import_state(over) && !fetcher.import_state(under) &&
          !fetcher.import_state({}), "Taille exacte");
    for (auto [index,value] : std::array<std::array<std::uint8_t,2>,8>{{
        {0,2},{1,5},{2,2},{3,17},{8,0x31},{9,0x18},{13,4},{30,1}}}) {
        auto bad=valid;
        bad[index]=value;
        check(!fetcher.import_state(bad) && snapshot(fetcher)==valid,"Refus atomique");
    }
    auto bad=valid;
    bad[1]=3; bad[2]=1;
    check(!fetcher.import_state(bad) && snapshot(fetcher)==valid,"Phase push invalide");
    // Les slots non utilisés sont canoniquement nuls, y compris après consommation.
    for (unsigned i=0;i<8;++i) static_cast<void>(fetcher.pop());
    const auto empty=snapshot(fetcher);
    for (unsigned i=13;i<empty.size();++i) check(empty[i]==0,"Slot consommé non persisté");
    valid[4]=0x78; valid[5]=0x56; valid[6]=0x34; valid[7]=0x12;
    check(fetcher.import_state(valid) && fetcher.tile_number()==0x12345678u &&
          snapshot(fetcher)==valid, "Compteur tuiles LE 32 bits");
}

void latched_planes() {
    BgFetcher a,b;
    BgFetcher::Vram vram{};
    vram[0][0x1800]=1;
    vram[1][0x1800]=0x0f;
    tick(a,vram,2);
    vram[0][0x1800]=0;
    vram[1][0x1800]=0;
    vram[1][16]=0xff;
    tick(a,vram,2);
    vram[1][16]=0;
    vram[1][17]=0xff;
    tick(a,vram);
    const auto half=snapshot(a);
    check(half[1]==2 && half[2]==1 && half[10]==0x0f && half[11]==0xff &&
          b.import_state(half), "Plan bas verrouillé, plan haut en attente");
    tick(a,vram); tick(b,vram);
    check(snapshot(a)==snapshot(b) && a.tile_number()==1,"Reprise plan haut");
    for (unsigned i=0;i<8;++i) {
        const auto pa=a.pop(),pb=b.pop();
        check(pa.index==3 && pb.index==3 && pa.attributes==0x0f && pb.attributes==0x0f,
              "Ne relit pas les plans/attributs déjà capturés");
    }
}

void backpressure_and_wrap() {
    BgFetcher a,b;
    BgFetcher::Vram vram{};
    for (unsigned i=0;i<4;++i) {
        vram[0][0x1800+i]=static_cast<std::uint8_t>(i);
        vram[1][0x1800+i]=static_cast<std::uint8_t>(i);
    }
    vram[0][0]=0xff; vram[0][17]=0xff;
    vram[0][32]=0xff; vram[0][33]=0xff;
    tick(a,vram,32);
    auto full=snapshot(a);
    check(full[1]==3 && full[3]==16 && a.tile_number()==2 &&
          b.import_state(full),"Push bloqué FIFO pleine");
    for (unsigned i=0;i<8;++i) same_pixel(a,b);
    auto waiting=snapshot(a);
    check(waiting[1]==3 && waiting[3]==8 && b.import_state(waiting), "Push en attente après consommation");
    tick(a,vram); tick(b,vram);
    check(snapshot(a)==snapshot(b) && a.tile_number()==3,"Push débloqué");
    for (unsigned i=0;i<9;++i) same_pixel(a,b);
    const auto wrapped=snapshot(a);
    check(wrapped[3]==7 && wrapped[13]==3 && wrapped[14]==2 &&
          b.import_state(wrapped), "Anneau circulaire en ordre logique");
    for (unsigned i=0;i<7;++i) same_pixel(a,b);
    check(a.empty() && b.empty(),"Vidage FIFO");
}

void dot_replay_window() {
    BgFetcher a,b;
    BgFetcher::Vram vram{};
    for (unsigned i=0;i<0x2000;++i) {
        vram[0][i]=static_cast<std::uint8_t>(i*7u+(i>>5));
        vram[1][i]=static_cast<std::uint8_t>(i*13u+(i>>3));
    }
    // Le même fetcher sert au fond et à la fenêtre : un restart change la carte et les coordonnées.
    for (unsigned dot=0;dot<420;++dot) {
        const bool window=dot>=173;
        if (dot==173) a.reset();
        const auto saved=snapshot(a);
        check(b.import_state(saved), "Checkpoint à chaque dot");
        const auto map=window?0x1c00u:0x1800u;
        const auto x=a.tile_number()*8u+(window?0u:24u);
        const auto y=window?7u:19u+dot/31u;
        const bool unsigned_tiles=!window;
        a.tick(vram,map,x,y,unsigned_tiles); b.tick(vram,map,x,y,unsigned_tiles);
        check(snapshot(a)==snapshot(b) && a.empty()==b.empty(), "Rejeu BG/fenêtre");
        if (dot%3!=0 && !a.empty()) same_pixel(a,b);
        vram[1][dot]=static_cast<std::uint8_t>(dot);
    }
}
}

int main() {
    format_and_rejections();
    latched_planes();
    backpressure_and_wrap();
    dot_replay_window();
}
