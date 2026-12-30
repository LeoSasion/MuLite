#pragma once
// Single-client test scene. Keep offline motion out of the network input path.
#if defined(MU_BENCHMARK)
#include "game/entity/PaladinDisplace.h"
#include "game/entity/EntityTypes.h"
#include "game/item/ItemDefines.h"
#include "game/terrain/TowerGrid.h"
#include "globals.h"
#include "functions.h"

namespace PaladinReview {
struct LocalSkill {
    PaladinTravel::Skill body;
    using Target=PaladinTravel::Target;
    struct Blocking {
        int x,y;
        bool operator()(int tx,int ty) const {
            if (!LiteMaps::Playable(MAP_LOST_TOWER,tx,ty)) return true;
            const auto mask=TowerGrid::WallAt(tx,ty);
            const auto allowed=0x20 | ((tx==x && ty==y) ? 2 : 0);
            return (mask & ~allowed)!=0;
        }
    };
    static bool equipped(const CHARACTER* h) {
        if (!IsPaladin(h) || h->Dead || !h->Object.Live || h->Change ||
            h->Helper.Type==818 || h->Helper.Type==819) return false;
        const int w=h->Weapon[0].Type,s=h->Weapon[1].Type;
        const auto* items=reinterpret_cast<const ITEM_ATTRIBUTE*>(ItemAttribute_Base());
        return w>=MODEL_SWORD && w<MODEL_AXE && s>=MODEL_SHIELD && s<MODEL_HELM &&
               items && !items[w-MODEL_SWORD].TwoHand;
    }
    using Point=PaladinTravel::Point;
    // Call from the local input tick after the UI has handled the cursor.
    // Use the continuous terrain intersection, not the selected tile centre.
    static bool pick(Point& point) {
        if (MouseOnWindow) return false;
        Camera_BuildMouseRay(int(MouseX),int(MouseY),reinterpret_cast<float*>(&DAT_083a4110));
        RenderTerrain(1);
        if (!SelectFlag || !std::isfinite(DAT_083a4130) || !std::isfinite(DAT_083a4134)) return false;
        point={DAT_083a4130,DAT_083a4134};
        return true;
    }
    bool startFromCursor(CHARACTER* h,int id,const Target* target=nullptr) {
        Point landing;
        if (body.active() || !PaladinTravel::aimable(id) || !equipped(h) || !pick(landing)) return false;
        return start(h,id,target,&landing);
    }
    bool start(CHARACTER* h,int id,const Target* target=nullptr,const Point* landing=nullptr) {
        if (!equipped(h) || body.active()) return false;
        auto& o=h->Object;
        const float x=o.Position[0],y=o.Position[1];
        if (!body.start(id,{x,y},o.Angle[2],o.Scale,o.Position[2]-RequestTerrainHeight(x,y),
                        Blocking{h->PositionX,h->PositionY},target,landing)) return false;
        h->Movement=h->PathCurrent=h->PathSubstep=h->PathNum=h->JumpTime=0;
        SetPlayerStop(h);
        return true;
    }
    void tick(CHARACTER* h,float dt,const Target* target=nullptr) {
        if (!equipped(h)) { body={}; PaladinSword::preview={}; return; }
        if (!body.active()) return;
        SetPlayerStop(h);
        const int id=body.clip;
        body.advance(dt,Blocking{h->PositionX,h->PositionY},target);
        const float x=body.pos.x,y=body.pos.y;
        auto& o=h->Object;
        if (id>=0) o.Angle[2]=body.facing();
        o.Position[0]=x;
        o.Position[1]=y;
        o.Position[2]=RequestTerrainHeight(x,y)+body.height;
        h->PositionX=h->TargetX=int(x/100.f);
        h->PositionY=h->TargetY=int(y/100.f);
        if (!body.active()) PaladinSword::preview={};
        else if (body.falling) PaladinSword::preview={PaladinSword::Fall,.4f,0.f};
        else PaladinSword::preview={id,body.phase(),0.f};
    }
    void interrupt() {
        body.cancel();
        PaladinSword::preview={};
    }
};
}
#endif
