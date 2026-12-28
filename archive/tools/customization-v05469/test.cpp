#include "appearance.hpp"
#include <algorithm>
#include <array>
#include <cstdlib>
#include <iostream>
using namespace slycoop::custom05469;
namespace {
int count=0;
void check(bool yes,const char* expression,int line){
    ++count;if(!yes){std::cerr<<"FAIL line "<<line<<": "<<expression<<"\n";std::exit(1);}
}
#define CHECK(...) check(static_cast<bool>((__VA_ARGS__)),#__VA_ARGS__,__LINE__)
constexpr U16 mask_for(Part p,Part q){return bit(p)|bit(q);}
constexpr std::array chars{
    CharacterSpec{Character::sly,101,all_parts,all_items},
    CharacterSpec{Character::bentley,202,mask_for(Part::shirt,Part::name_label),0},
    CharacterSpec{Character::murray,303,bit(Part::gloves),0},
    CharacterSpec{Character::carmelita_prologue,404,mask_for(Part::jacket,Part::name_label),0},
    CharacterSpec{Character::carmelita_snow,405,0,0},
    CharacterSpec{Character::carmelita_tango,406,0,0},
    CharacterSpec{Character::sly_tango,407,0,0},
    CharacterSpec{Character::first_extra,501,0,0}
};
constexpr std::array items{
    SlotSpec{Character::sly,SlotKind::outfit,5,111},
    SlotSpec{Character::sly,SlotKind::belt_emblem,6,222},
    SlotSpec{Character::sly,SlotKind::mask,7,333}
};
Record good(){
    Record r{7,29,{Character::sly,5,6,7,{}}};
    r.appearance.tint[static_cast<unsigned>(Part::jacket)]={1,127,255,255};
    r.appearance.tint[static_cast<unsigned>(Part::name_label)]={255,0,0,120};
    return r;
}
}
int main(){
    Catalog cat(chars,items);
    static_assert(record_bytes==56);
    const auto r=good();
    const auto w=encode(r);CHECK(w);CHECK(decode(*w)==r);
    CHECK((*w)[0]=='S'&&(*w)[3]==1&&(*w)[7]==7&&(*w)[11]==29&&(*w)[13]==1);
    auto resolved=cat.resolve(r.appearance);
    CHECK(resolved);CHECK(resolved->native_character==101);
    CHECK(resolved->native_outfit==111&&resolved->native_emblem==222&&resolved->native_mask==333);
    // Every stable logical ID round-trips independently of runtime availability.
    unsigned known_count=0;
    for(unsigned n=0;n<=0xffffu;++n) {
        auto a=Record{2,1,{static_cast<Character>(n),0,0,0,{}}};
        if(!known(a.appearance.character))continue;
        ++known_count;auto bytes=encode(a);
        CHECK(bytes);CHECK(decode(*bytes)==a);
    }
    CHECK(known_count==character_count);CHECK(!known(static_cast<Character>(0)));
    CHECK(!known(static_cast<Character>(8)));CHECK(!known(static_cast<Character>(0x11f)));
    CHECK(!known(static_cast<Character>(65535)));
    std::array<U8,record_bytes+1> long_wire{};
    std::copy(w->begin(),w->end(),long_wire.begin());
    CHECK(!decode(long_wire));
    for(std::size_t n=0;n<record_bytes;++n)CHECK(!decode(std::span(*w).first(n)));
    for(unsigned i=0;i<4;++i){auto bad=*w;bad[i]^=0x80;CHECK(!decode(bad));}
    auto bad=*w;std::fill_n(bad.begin()+4,4,0);CHECK(!decode(bad));
    bad=*w;std::fill_n(bad.begin()+8,4,0);CHECK(!decode(bad));
    bad=*w;bad[12]=0xFF;CHECK(!decode(bad));
    bad=*w;bad[14]=1;CHECK(!decode(bad));
    bad=*w;bad[16]=1;CHECK(!decode(bad));
    bad=*w;bad[18]=1;CHECK(!decode(bad));
    // Noncanonical disabled tint rejected rather than leaking stale data.
    bad=*w;bad[20]=1;CHECK(!decode(bad));auto invalid=r;
    invalid.appearance.tint[0]={255,0,0,0};CHECK(!encode(invalid));
    // Logical IDs are not permission or availability; every lookup must resolve locally.
    auto a=Appearance{Character::carmelita_prologue};CHECK(cat.resolve(a));
    a.tint[static_cast<unsigned>(Part::jacket)]={5,6,7,40};CHECK(cat.resolve(a));
    a.tint[static_cast<unsigned>(Part::shirt)]={5,6,7,20};CHECK(!cat.resolve(a));
    a={Character::carmelita_snow};CHECK(cat.resolve(a));
    a={Character::carmelita_tango};CHECK(cat.resolve(a));
    a={Character::last_extra};CHECK(!cat.resolve(a));
    a=r.appearance;a.outfit=6;CHECK(!cat.resolve(a)); // belt emblem isn't an outfit
    a=r.appearance;a.character=Character::bentley;CHECK(!cat.resolve(a));
    auto duplicate=std::array{chars[0],chars[0]};CHECK(!Catalog(duplicate).available(Character::sly));
    auto duplicateItems=std::array{items[0],items[0]};a={Character::sly,5};CHECK(!Catalog(chars,duplicateItems).resolve(a));
    auto missing=std::array{CharacterSpec{Character::sly,0,all_parts,all_items}};CHECK(!Catalog(missing).available(Character::sly));
    auto unknownMask=std::array{CharacterSpec{Character::sly,101,0xffff,0}};CHECK(!Catalog(unknownMask).available(Character::sly));
    auto unknownItem=std::array{CharacterSpec{Character::sly,101,0,0x80}};CHECK(!Catalog(unknownItem).available(Character::sly));
    auto nullItem=std::array{SlotSpec{Character::sly,SlotKind::outfit,5,0}};CHECK(!Catalog(chars,nullItem).resolve(a));
    CHECK(bit(static_cast<Part>(255))==0&&bit(static_cast<SlotKind>(255))==0);
    // Host-bound player slot, stale generation and revision protection.
    ReplicaBook book;
    CHECK(!book.join(8,7));CHECK(!book.join(1,0));CHECK(book.join(0,7));CHECK(book.join(1,8));
    CHECK(!book.join(0,8));CHECK(book.ingest(0,*w,cat)==Decision::accepted);
    CHECK(book.latest(0)&&*book.latest(0)==r);
    CHECK(book.accept(1,r,cat)==Decision::wrong_generation);
    CHECK(book.accept(0,r,cat)==Decision::stale);
    CHECK(book.ingest(8,*w,cat)==Decision::inactive);CHECK(!book.latest(8));
    CHECK(book.accept(0,invalid,cat)==Decision::malformed);
    auto next=r;next.revision++;next.appearance.outfit=99;
    CHECK(book.accept(0,next,cat)==Decision::unavailable);
    CHECK(*book.latest(0)==r);next.appearance.outfit=5;CHECK(book.accept(0,next,cat)==Decision::accepted);
    // Invalid records don't advance revision. Opposite clients/independent appearance.
    auto guest=r;guest.peer_generation=8;guest.revision=1;guest.appearance={Character::murray};
    CHECK(book.accept(1,guest,cat)==Decision::accepted);CHECK(*book.latest(1)==guest);
    auto snap=book.snapshot();CHECK(snap[0]==next&&snap[1]==guest&&!snap[2]);
    CHECK(!book.leave(1,7));CHECK(book.leave(1,8));CHECK(!book.latest(1));CHECK(!book.snapshot()[1]);
    CHECK(!book.join(1,8));CHECK(!book.join(1,7));CHECK(book.join(1,9));
    CHECK(book.accept(1,guest,cat)==Decision::wrong_generation);
    guest.peer_generation=9;CHECK(book.accept(1,guest,cat)==Decision::accepted);
    CHECK(guest.revision==1);
    guest.revision=UINT32_MAX;CHECK(book.accept(1,guest,cat)==Decision::accepted);
    guest.revision=1;CHECK(book.accept(1,guest,cat)==Decision::stale);
    CHECK(book.leave(0,7));CHECK(book.join(0,8));CHECK(book.accept(0,next,cat)==Decision::wrong_generation);
    for(unsigned i=2;i<peer_count;++i){ CHECK(book.join(i,9));CHECK(book.accept(i,guest,cat)==Decision::accepted);}
    CHECK(book.snapshot()[7]);CHECK(!book.snapshot()[0]);
    std::cout<<"appearance: "<<count<<" checks passed\n";
}
