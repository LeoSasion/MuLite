// Private, headless Linux peers for a disposable loopback GameServer.
// Use the game's guest login, packet framing, authenticated transport, inbox,
// path planner and movement encoder. We drive POSIX sockets here so each
// peer can use a separate SecureChannel. No rendering or hardware FPS.
#include "stdafx.h"
#include "game/terrain/TowerFloor.h"
#include "game/terrain/TowerGrid.h"
#include "net/Protocol/GameServerProtocol.h"
#include <filesystem>
#include "app/config/ServerConfig.h"
#include "net/Network.h"
#include "net/GuestKey.h"
#include "net/SecureChannel.h"
#include "net/ServerTrust.h"
#include "net/PacketInbox.h"
#include "net/crypto/SecureRandom.h"
#include "net/Protocol/ProtocolBase.h"
#include "platform/ITimer.h"
#include "platform/Posix/PosixIdentity.h"
#include "net/Protocol/ProtocolVersion.h"
#include <chrono>
#include <cassert>
#include <cstring>
#include <cstdio>
#include <fstream>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <poll.h>

// globals.cpp initializes the texture table even in a headless fixture.
namespace ResourceTables { char* TextureBase() { return nullptr; } }
using Clock = std::chrono::steady_clock;
static unsigned nowms() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now().time_since_epoch()).count();
}
namespace Platform {
struct Time final : ITimer {
    int64_t CounterFrequency() override { return 0; }
    bool ReadCounter(int64_t&) override { return false; }
    LocalDateTime LocalTime() override { return {}; }
    uint32_t Ticks() override { return nowms(); }
    uint32_t MultimediaTicks() override { return nowms(); }
    void SleepMilliseconds(uint32_t) override {}
    TimerStart Start() override { return {}; }
    double Wait(const TimerStart&, double) override { return 0; }
    void Shutdown() override {}
};
ITimer& GetTimer() { static Time clock; return clock; }
}
extern "C" void DbgLogPublic(const char* message) { std::fprintf(stderr,"%s\n",message); }
struct Peer {
    int fd = -1;
    SecureChannel channel;
    PacketInbox inbox;
    PacketInbox::Bytes queued;
    CNetwork network;
    int index=-1, klass=-1, x=-1, y=-1;
    int slot=-1,acks=0,hits=0,casts=0,deaths=0,killer=-1,regens=0,heartbeats=0,errors=0,hp=0;
    unsigned lastBeat=0, mana=0, positive=0, observedDeaths=0;
    Proto::PMSG_NEW_CHARACTER_CALC_SEND stats{};
    void activate();
    std::string response;
    bool joined=false;

    void writeAll(const BYTE* data, std::size_t size) {
        while (size) {
            const auto n=::send(fd,data,size,MSG_NOSIGNAL);
            assert(n>0);
            data+=n;
            size-=n;
        }
    }

    void connectServer(int port) {
        // Only trust the public identity printed by this temporary server.
        std::string pin;
        std::ifstream("../public.txt") >> pin;
        assert(pin.size()==64);
        BYTE pk[32];
        assert(ServerTrust::ParseKey(pin.c_str(),pk));
        BYTE nonce[32];
        assert(SecureRandomBytes(nonce,sizeof(nonce)));
        channel.BeginClient(nonce,[pk](const BYTE* key,const BYTE* previous,const BYTE* rotation){
            return ServerTrust::Decide(true,pk,key,previous,rotation)==ServerTrust::Result::Trusted;
        });
        fd=::socket(AF_INET,SOCK_STREAM,0);
        assert(fd>=0);
        sockaddr_in address{};
        address.sin_family=AF_INET;
        address.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
        address.sin_port=htons(port);
        assert(::connect(fd,(const sockaddr*)&address,sizeof(address))==0);
        GuestKey::SetEndpoint("127.0.0.1",port);
    }

    void readFrames() {
        BYTE buf[8192];
        const int n=::recv(fd,buf,sizeof(buf),0);
        assert(n>0 && channel.Receive(buf,n,queued));
        BYTE reply[SecureChannel::ClientHelloSize];
        auto used=channel.TakeReply(reply);
        if(used) writeAll(reply,used);
        assert(inbox.Split(queued));
        PacketInbox::Bytes p;
        bool serial;
        while(inbox.Pop(p,serial)) {
            const int h=(p[0]==0xc2)?3:2;
            const unsigned head=p[h], sub=(p.size()>std::size_t(h+1))?p[h+1]:0;
            if(head==0xf1 && sub==0) {
                assert(p.size()>=14 && p[4]==1);
                index=p[5]*256+p[6];
                assert((p[12]*256+p[13])==MU_PROTOCOL_VERSION);
                BYTE hwid[40]={0xc1,40,0xf1,5};
                Platform::PosixIdentity local("../identity.txt", "../identity.txt");
                char fixture[36];
                const char* error=nullptr;
                assert(local.Read(fixture,error));
                std::memcpy(hwid+4,fixture,36);
                gNetwork.Send(hwid,sizeof(hwid));
                assert(gNetwork.SendGuestHello());
            } else if(head==0xf1 && sub==1) {
                assert(GuestKey::ValidWelcome(p.data(),p.size()));
                response.assign((char*)p.data()+5,10);
                klass=p[15];
                BYTE enter[4+Proto::kCharacterNameSize]={0xc1,4+Proto::kCharacterNameSize,0xf3,3};
                std::memcpy(enter+4,p.data()+5,10);
                gNetwork.SendC1(enter,sizeof(enter));
            } else if(head==0xf3 && sub==3) {
                assert(p.size()>=sizeof(Proto::PMSG_CHARACTER_INFO_SEND) && p[6]==4);
                x=p[4]; y=p[5];
                // Recv_Character::ApplyViewStats reads the last 17 DWORDs
                // of the embedded 35-DWORD block as the F3/E1 payload.
                assert(p.size()>=sizeof(Proto::PMSG_CHARACTER_INFO_SEND)+35*4);
                static_assert(sizeof(stats)==4+17*4);
                auto* view=p.data()+sizeof(Proto::PMSG_CHARACTER_INFO_SEND);
                std::memcpy(reinterpret_cast<BYTE*>(&stats)+4,view+18*4,17*4);
                hp=stats.ViewCurHP;
                mana=stats.ViewCurMP;
                joined=true;
            } else if(head==0xf3&&sub==0xe1&&p.size()>=sizeof(stats)) {
                std::memcpy(&stats,p.data(),sizeof(stats));
            } else if(head==0x0e) {
                ++heartbeats;
            } else if(head==0x10 && p.size()>=8 && ((p[3]&127)*256+p[4])==index) {
                x=p[5]; y=p[6]; ++acks;
            } else if(head==0x11 && p.size()>=7 && ((p[3]&127)*256+p[4])==index) {
                x=p[5]; y=p[6]; ++errors;
            } else if(head==0x19 && p.size()>=8 && ((p[4]&127)*256+p[5])==index) {
                ++casts;
            } else if(head==0x15 && p.size()>=16 && ((p[3]&127)*256+p[4])==index) {
                unsigned damage;
                std::memcpy(&hp,p.data()+8,4);
                std::memcpy(&damage,p.data()+12,4);
                ++hits; // 0x15 includes misses and periodic poison damage.
                if (damage) ++positive;
            } else if(head==0x27 && sub==0xff && p.size()>=16) {
                std::memcpy(&mana,p.data()+8,4);
            } else if(head==0x17 && p.size()>=8 && ((p[3]&127)*256+p[4])==index) {
                killer=(p[6]&127)*256+p[7]; ++deaths;
            } else if(head==0x17 && p.size()>=8 && ((p[6]&127)*256+p[7])==index) {
                ++observedDeaths;
            } else if(head==0xf3 && sub==4) {
                assert(p.size()>=32&&p[6]==4);
                x=p[4]; y=p[5];
                std::memcpy(&hp,p.data()+20,4); ++regens;
            }
        }
    }

    void closeServer() {
        assert(joined);
        ::close(fd);
        fd=-1;
    }
};
static Peer* current=nullptr;
namespace NetChannel {
bool IsOpen() { return current && current->fd>=0; }
int Send(const char* data,int n) {
    assert(IsOpen()&&current->channel.IsReady());
    BYTE buf[SecureChannel::MaxPlain+SecureChannel::Overhead];
    auto size=current->channel.Seal((const BYTE*)data,n,buf);
    assert(size);
    current->writeAll(buf,size);
    return n;
}
}
// CNetwork owns the per-session send serial. Switch it along with the
// socket and the private directory used by GuestKey::LoadOrCreate.
void Peer::activate() {
    if(current==this) return;
    if(current) current->network=gNetwork;
    current=this;
    gNetwork=network;
    const auto target=std::filesystem::path("..")/("peer"+std::to_string(slot));
    std::filesystem::create_directories(target/"User");
    std::filesystem::current_path(target);
}
static void beat(Peer& peer) {
    if(!peer.joined||nowms()-peer.lastBeat<1000) return;
    peer.activate();
    Proto::PMSG_LIVE_CLIENT_RECV pkt{};
    pkt.header={0xc1,sizeof(pkt),0x0e};
    peer.lastBeat=pkt.TickCount=nowms();
    pkt.PhysiSpeed=peer.stats.ViewPhysiSpeed;
    pkt.MagicSpeed=peer.stats.ViewMagicSpeed;
    gNetwork.Send((const BYTE*)&pkt,sizeof(pkt));
}
static Peer party[9];
static int players=0;
static void pump(int ms) {
    const auto t0=nowms();
    while(nowms()-t0<(unsigned)ms) {
        pollfd descriptors[9]{};
        for(int i=0;i<players;++i) {
            auto& p=party[i];
            descriptors[i]={p.fd,POLLIN,0};
            if(p.fd>=0) beat(p);
        }
        int ready=::poll(descriptors,players,20);
        assert(ready>=0);
        for(int i=0;i<players;++i) {
            if(descriptors[i].revents & POLLIN) {
                party[i].activate();
                party[i].readFrames();
            }
            assert(!(descriptors[i].revents&(POLLHUP|POLLERR|POLLNVAL)));
        }
    }
}
static unsigned plan(Peer& peer,int tx,int ty) {
    CHARACTER c{};
    assert(Path_FindRoute(peer.x,peer.y,tx,ty,&c.PathCurrent,0.f));
    assert(c.PathNum>=2 && c.PathNum<=15);
    const int last=c.PathNum-1;
    std::printf("PATH,%d,%d,%d,%d,%d,%d\n",peer.index,peer.x,peer.y,c.PathX[last],c.PathY[last],last);
    c.TargetX=peer.x; c.TargetY=peer.y;
    peer.activate();
    Combat_SendMovePathPacket(&c,&c.Object);
    return last;
}
static void travel(Peer& peer,int tx,int ty) {
    for(int n=0;n<6&&(peer.x!=tx||peer.y!=ty);++n) {
        int prev=peer.acks;
        unsigned steps=plan(peer,tx,ty);
        pump(550*steps+500);
        assert(peer.acks==prev+1);
    }
    assert(peer.x==tx&&peer.y==ty);
}
// Preserve the test counters across the reconnect. Network and client
// state must be new, including the send serial and the authenticated session.
static void reconnectDuringBattle(Peer& p, Peer& other, int port, const char* phase) {
    const int slot=p.slot, before=p.index, klass=p.klass, previous=p.hp;
    const auto name=p.response;
    const int deaths=p.deaths, regens=p.regens, hits=p.hits, errors=p.errors;
    const unsigned positive=p.positive;
    const int beats=p.heartbeats;
    const auto maxHP=p.stats.ViewMaxHP;
    other.activate();
    p.closeServer();
    pump(1100);
    p=Peer{};
    p.slot=slot;
    p.deaths=deaths;
    p.regens=regens;
    p.hits=hits;
    p.errors=errors;
    p.positive=positive;
    p.heartbeats=beats;
    p.activate();
    p.connectServer(port);
    for(int i=0;i<100&&!p.joined;++i) pump(100);
    assert(p.joined);
    std::printf("RETURN,%s,%d,%d,%d,%d,%u,%d,%d\n",phase,before,p.index,previous,p.hp,p.stats.ViewMaxHP,p.x,p.y);
    assert(p.response==name && p.klass==klass && p.stats.ViewMaxHP==maxHP);
    assert(p.x==205 && p.y==75);
    assert((p.hp==0)==(previous==0));
    if (previous>0 && previous<int(maxHP)) {
        assert(p.hp>0 && p.hp<int(maxHP));
    }
    if (previous==int(maxHP)) assert(p.hp==previous);
}

static int reconnect(int port,int rounds) {
    std::string guest;
    int klass=-1;
    for(int n=0;n<rounds;++n) {
        const unsigned start=nowms();
        Peer peer;
        current=&peer;
        gNetwork=CNetwork{};
        peer.connectServer(port);
        while(!peer.joined) {
            pollfd poller{peer.fd,POLLIN,0};
            assert(::poll(&poller,1,5000)>0);
            peer.readFrames();
        }
        if (!n) { guest=peer.response; klass=peer.klass; }
        assert(guest==peer.response && klass==peer.klass && peer.index>=0);
        assert(peer.x==205 && peer.y==75 && peer.hp>0);
        std::printf("JOIN,%d,%d,%d,%d,%d,%u\n",n+1,peer.index,peer.klass,peer.x,peer.y,nowms()-start);
        usleep(150000);
        peer.closeServer();
        current=nullptr;
        usleep(400000);
    }
    std::printf("PASS,%d\n",rounds);
    return 0;
}

int main(int argc,char**argv) {
    assert(argc==4);
    setvbuf(stdout,nullptr,_IOLBF,0);
    std::string protocolVersion;
    for (char c: ServerConfig::ClientVersion) if(c>='0'&&c<='9') protocolVersion+=c;
    assert(protocolVersion.size()==5);
    for(int i=0;i<5;++i) Version[i]=BYTE(protocolVersion[i]+i+1);
    std::memset(Serial,0,16);
    std::memcpy(Serial,ServerConfig::ServerSerial,std::min(size_t(16),std::strlen(ServerConfig::ServerSerial)));
    const int rounds=std::atoi(argv[2]);
    assert(rounds>0);
    if (!std::strcmp(argv[3],"login")) return reconnect(std::atoi(argv[1]),rounds);
    const bool rejoin=!std::strcmp(argv[3],"rejoin");
    assert(rejoin || !std::strcmp(argv[3],"battle"));
    Tower::ready=true;
    TowerFloor::Data floor;
    FILE* file=std::fopen("../Floor1.mlt","rb");
    assert(file&&TowerFloor::Read(file,floor));
    std::fclose(file);
    TowerGrid::Load(floor);
    int mage=-1;
    for(int n=0;n<9 && (n<2||mage<0);++n) {
        auto& p=party[n];
        ++players;
        p.slot=n+1;
        p.activate();
        p.connectServer(std::atoi(argv[1]));
        for(int i=0;i<100&&!p.joined;++i) pump(100);
        assert(p.joined);
        if(p.klass==8) mage=n;
        std::printf("JOIN,%d,%d,%d,%d,%u,%u,%u\n",p.index,p.klass,p.x,p.y,p.stats.ViewMaxHP,p.stats.ViewPhysiSpeed,p.stats.ViewMagicSpeed);
    }
    // The game assigns classes randomly. A missing mage is a fixture
    // skip, never a successful battle run. No class or stat is overridden.
    if (mage<0) {
        std::puts("SKIP,no mage assigned in nine guest slots");
        return 77;
    }
    const int other=mage?0:1;
    Peer& caster=party[mage];
    Peer& victim=party[other];
    for(int n=0;n<players;++n) if(n!=mage&&n!=other) party[n].closeServer();
    pump(1600);
    travel(caster,205,85);
    for(int turn=1;turn<=rounds;++turn) {
        auto start=nowms();
        assert(victim.regens==turn-1);
        travel(victim,204,85);
        int attacks=0, prior=caster.casts, damage=victim.hits;
        bool wounded=false;
        // Cycle through disconnects while wounded, dead, and just revived.
        const int slot=rejoin ? turn%3 : -1;
        while(victim.deaths<turn&&attacks<100) {
            // Fire Ball, Meteorite, and Poison. Cast only on the other guest.
            const BYTE spell[]={4,2,4,2,4,1};
            const BYTE pkt[]={0xc1,6,0x19,spell[attacks%6],BYTE(victim.index>>8),BYTE(victim.index)};
            caster.activate();
            gNetwork.Send(pkt,sizeof(pkt));
            ++attacks;
            pump(700);
            if(slot==1 && !wounded && victim.hp>0 && victim.hp<int(victim.stats.ViewMaxHP)) {
                reconnectDuringBattle(victim,caster,std::atoi(argv[1]),"wounded");
                wounded=true;
                pump(1400);
                travel(victim,204,85);
            }
            if(attacks%10==0) std::printf("CAST,%d,%d,%d,%d,%d,%d,%d,%d\n",turn,attacks,caster.casts-prior,victim.hits-damage,caster.errors,victim.hp,caster.heartbeats,victim.heartbeats);
        }
        assert(victim.deaths==turn && victim.killer==caster.index);
        assert(victim.hits>damage && caster.casts>prior);
        if(slot==1) assert(wounded);
        if(slot==2) {
            assert(victim.hp==0);
            reconnectDuringBattle(victim,caster,std::atoi(argv[1]),"dead");
        }
        for(int i=0;i<120&&victim.regens<turn;++i) pump(100);
        assert(victim.regens==turn && victim.hp>0);
        assert(TowerGrid::WallAt(victim.x, victim.y)&1);
        if(slot==0) {
            assert(victim.hp==int(victim.stats.ViewMaxHP));
            reconnectDuringBattle(victim,caster,std::atoi(argv[1]),"alive");
        }
        std::printf("ROUND,%d,%d,%d,%d,%d,%d,%d,%d,%d,%u\n",turn,attacks,caster.casts-prior,victim.hits-damage,victim.deaths,victim.regens,victim.x,victim.y,victim.hp,nowms()-start);
        pump(1400);
    }
    assert(caster.heartbeats && victim.heartbeats && victim.positive);
    assert(caster.observedDeaths==unsigned(rounds));
    assert(!caster.errors && !victim.errors);
    std::printf("STATS,%u,%u,%d,%d,%u\n",victim.positive,caster.observedDeaths,
                caster.heartbeats,victim.heartbeats,caster.mana);
    std::printf("PASS,%d,%d,%d,%d,%d,%d,%d\n",rounds,caster.casts,victim.hits,victim.deaths,victim.regens,caster.errors,victim.errors);
    caster.closeServer();
    victim.closeServer();
}
