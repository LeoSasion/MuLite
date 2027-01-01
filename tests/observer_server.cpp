// Link the actual GameServer. Virtualize only monotonic time and the last
// socket send. Inputs are emitted by the client movement functions.
#include "stdafx.h"
#include "ItemManager.h"
#include "Map.h"
#include "ObjectManager.h"
#include "Protocol.h"
#include "ServerInfo.h"
#include <cassert>
#include <chrono>
#include <fstream>
#include <cstring>
#include <string>

static int ms;
using Clock=std::chrono::steady_clock;
extern "C" Clock::time_point __wrap__ZNSt6chrono3_V212steady_clock3nowEv()
{
    return Clock::time_point(std::chrono::milliseconds(ms));
}
constexpr int sender=OBJECT_START_USER+1, observer=sender+1;
static int ack, seen, hints, corrections;
static BYTE facing, broadcast[8];
static int destX,destY;
extern "C" bool __wrap__ZN14CSocketManager8DataSendEiPhi(void*, int index, BYTE* msg, int size)
{
    if (size>=3 && msg[2]==0x11) ++corrections;
    if (size>=3 && msg[2]==0x10) {
        assert(size==8 && msg[0]==0xc1 && msg[1]==8 && msg[3]*256+msg[4]==sender);
        assert(msg[5]==destX && msg[6]==destY && (msg[7]>>4)==facing);
        if (index==sender) {
            ++ack;
            assert((msg[7]&15)==0);
        } else {
            assert(index==observer);
            ++seen;
            std::memcpy(broadcast,msg,sizeof broadcast);
            hints=msg[7]&15;
        }
    }
    return true;
}

static void sendMove(PMSG_MOVE_RECV& msg,int hint)
{
    ack=seen=hints=corrections=0;
    facing=msg.path[0]>>4;
    CGMoveRecv(&msg,sender);
    if (ack!=1 || seen!=1 || hints!=hint || corrections) std::fprintf(stderr,"time=%d from=(%d,%d) to=(%d,%d) steps=%d ack=%d seen=%d hint=%d expected=%d corrections=%d pos=%d,%d budget=%d\n",ms,msg.x,msg.y,destX,destY,msg.path[0]&15,ack,seen,hints,hint,corrections,gObj[sender].X,gObj[sender].Y,gObj[sender].MoveBudget);
    assert(ack==1 && seen==1 && hints==hint && !corrections);
}

int main(int argc,char** argv)
{
    assert(argc==4);
    std::ofstream captures(argv[3],std::ios::binary);
    assert(captures);
    auto save = [&] { captures.write(reinterpret_cast<const char*>(broadcast), sizeof broadcast); };
    const std::string root=argv[1];
    gItemManager.Load((root+"/Item/Item.txt").c_str());
    assert(gTower.Load(root.c_str()));
    gServerInfo.m_MoveCheck=2;
    gServerInfo.m_MoveCheckTolerance=4;
    gServerInfo.m_MoveCheckBudget=2000;
    gServerInfo.m_MoveCheckTileTime=250;
    assert(gObjAllocData(sender));
    auto& p=gObj[sender];
    p.Index=sender;
    p.Type=OBJECT_USER;
    gObjCharZeroSet(sender);
    p.Connected=OBJECT_ONLINE;
    p.State=OBJECT_PLAYING;
    p.Live=1;
    p.Class=CLASS_FE;
    p.Map=LiteMaps::Tower;
    p.MoveSpeed=400;
    p.VpPlayer2[0].index=observer;
    p.VpPlayer2[0].state=OBJECT_PLAYING;
    p.VpPlayer2[0].type=OBJECT_USER;
    std::ifstream input(argv[2]);
    int hand,mid,end,total=0;
    static_assert(sizeof(PMSG_MOVE_RECV)==13 && sizeof(PMSG_MOVE_SEND)==8);
    while (input>>hand>>destX>>destY>>mid>>end) {
        PMSG_MOVE_RECV initial{},refresh{},stop{};
        for (auto* msg:{&initial,&refresh}) {
            for (unsigned i=0;i<sizeof(*msg);++i) {
                int value;
                assert(input>>value && value>=0 && value<256);
                reinterpret_cast<BYTE*>(msg)[i]=value;
            }
        }
        const int steps=initial.path[0]&15;
        assert(steps>=9 && steps<=14 && mid>0 && mid<end);
        stop.header.set(0x10,6);
        stop.x=destX;
        stop.y=destY;
        p.Inventory[1-hand].Clear();
        auto& item=p.Inventory[hand];
        item.Clear();
        item.m_Serial=300;
        item.m_Durability=30;
        item.Convert(hand?133:141,0,0,0,0);
        item.m_IsValidItem=true;
        assert(item.IsItem() && item.m_Slot==hand);
        for (int age:{0,100,200,300,400,1000}) {
            ms+=5000;
            const int start=ms;
            gTower.DelStandAttr(p.OldX,p.OldY);
            p.X=p.OldX=initial.x;
            p.Y=p.OldY=initial.y;
            p.PathCount=p.PathCur=0;
            p.PathTime=ms-age;
            p.MoveBudget=2000;
            p.MoveBudgetTime=ms;
            // Four fixture bytes followed by the three actual viewport frames.
            assert(mid<256);
            captures.put(initial.x).put(initial.y).put(hand).put(mid);
            sendMove(initial,0);
            save();
            for (int elapsed=20;elapsed<=end*40;elapsed+=20) {
                ms=start+elapsed;
                if (!(elapsed%100)) gObjectManager.ObjectMoveProc();
                if (elapsed==mid*40) { sendMove(refresh,steps); save(); }
            }
            sendMove(stop,0);
            save();
            assert(p.X==destX && p.Y==destY && !p.PathCount);
            ++total;
        }
    }
    captures.close();
    assert(captures && total==4704 && input.eof());

    // A same-endpoint detour must not be marked. Run across a clear area
    // using a NE, SE bend instead of two E steps. Also reject an overlong
    // start jump without notifying observers of any accepted movement.
    int x=0,y=0;
    for (int j=2; j<138 && !x; ++j) for (int i=162; i<=237 && !x; ++i) {
        bool ok=true;
        for (int k=0;k<=10;++k)
            if (gTower.GetAttr(i+k,j) || gTower.GetAttr(i+k,j-1)) ok=false;
        if (ok) { x=i; y=j; }
    }
    assert(x && y);
    destX=x+10;
    destY=y;
    p.X=x; p.Y=y;
    PMSG_MOVE_RECV route{},turn{};
    route.header.set(0x10,11);
    route.x=x; route.y=y;
    route.path[0]=0x3a;
    for (int i=1;i<=5;++i) route.path[i]=0x33;
    ms+=4000;
    sendMove(route,0);
    turn.header.set(0x10,9);
    turn.x=x+5; turn.y=y;
    turn.path[0]=0x35; turn.path[1]=0x24; turn.path[2]=0x33; turn.path[3]=0x30;
    ms+=2000;
    gObjectManager.ObjectMoveProc();
    sendMove(turn,0);
    ms+=1000;
    route.x=x;
    ack=seen=hints=corrections=0;
    CGMoveRecv(&route,sender);
    assert(!ack && !seen && !hints && corrections && p.X==x+5 && p.Y==y);
    std::puts("PASS 4704 client-paced stops, sender ACK, observer suffix, real detour and rejected jump");
}
