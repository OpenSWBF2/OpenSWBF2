#include <string.h>
#include <winsock2.h>
#include <string>
#include <ws2tcpip.h>

#include "NetMatch.h"
#include "NetSetup.h"
#include "CommandLine.h"
#include "pcNetSocket.h"
#include "NetComm.h"
#include "NetGame.h"
#include "GameSpyFL/nonport.h"
#include "NetPacket.h"
#include "NetWire.h"
#include "PebbleFL/Common/PblJournal.h"
#include "PebbleFL/Common/PblUnicode.h"
#include "Steam/gfGalaxy.h"

#include "Team.h"
#include "PlayerProfile.h"
#include "LuaCallbacks_Options.h"

const char* GetNextMissionForLobby();
const char* GetEncodedLobbyPassword();
extern bool netAutoAim, netAutoAssignTeams, netTeamDamage, netShowNames, netHeroesEnabled;
extern int netNumBots, netPlayerLimit, netMinPlayersToAutoLaunchDedicated;
extern int gSpawnInvicibility;
extern int netHeroRuleUnlock, netHeroRuleUnlockVal, netHeroRuleTeam;
extern int netHeroRulePlayer, netHeroRuleRespawn, netHeroRuleRespawnVal;

#include "Steam/gfSteamAuth.h"
#include "Steam/utf8.h"
#include "FLGuiManager.h"
#include "ShellLoop.h"
#include "PebbleFL/Common/PblRandom.h"
#include "RedEngineFL/Util/RedLog.h"

galaxy::api::IFriends* GetGalaxyFriends();
galaxy::api::IUser* GetGalaxyUser();
extern bool netLoginPending;
extern int netLoginFailureReason;
static void HandleQueryPackets();

// GLOBAL: SWBF2 0x01e64f30
char netLoginOverrideName[256];

// GLOBAL: SWBF2 0x01fa88d0
char const* netLoginErrorMessage;

// GLOBAL: SWBF2 0x01e64f04
int netLoginErrorLevel;

// GLOBAL: SWBF2 0x01e64f0c
gf::GalaxyLobbyDataListener* gGalaxyLobbyDataListener;

// GLOBAL: SWBF2 0x01e64f10
gf::GalaxyLobbyCreatedListener* gGalaxyLobbyCreatedListener;

// GLOBAL: SWBF2 0x01e64f14
gf::GalaxyAuthListener* gGalaxyAuthListener;

// GLOBAL: SWBF2 0x01e64f18
gf::GalaxyLobbyListListener* gGalaxyLobbyListListener;

// GLOBAL: SWBF2 0x01e64f1c
gf::GalaxyLobbyMemberStateListener* gGalaxyLobbyMemberStateListener;

// GLOBAL: SWBF2 0x01e64f20
gf::GalaxyLobbyLeftListener* gGalaxyLobbyLeftListener;

// GLOBAL: SWBF2 0x01e64f24
gf::GalaxyLobbyEnteredListener* gGalaxyLobbyEnteredListener;

// GLOBAL: SWBF2 0x01e64f28
gf::GalaxyLobbyOwnerChangeListener* gGalaxyLobbyOwnerChangeListener;

// GLOBAL: SWBF2 0x01e64f2c
int netNoCableCount;

extern int netDirectPort;
extern int updatePercent;
extern int netConnectState;
extern int netMatchOperation;
extern int netLobbyState;
extern int netLanRegisterState;
extern char const* gameErrorMsg;
extern int gameErrorLvl;
extern float netNextLanQueryTime;
extern int netLanQueryCount;
extern unsigned int netLanQuerySequence;
extern unsigned __int64 netLocalGSID;
extern bool netLobbyRequestPending;
extern bool netLeavingLobby;
extern bool netHandlingFindPacket;
// GLOBAL: SWBF2 0x007e8e8c
static NetArch archFilter = NET_ARCH_ANY;
extern unsigned __int64 netEnteredLobbyId;
extern unsigned __int64 netCreatedLobbyId;
extern unsigned __int64 netFindSessionId;
extern char netLocalIPText[18];
extern NetAddr myAddr;

galaxy::api::IMatchmaking* GetGalaxyMatchmaking();
void ProcessGalaxyData();
void StartRegisterLanGame();
void UpdateRegisterLanGame();
void EndFindLanGames();

void ReadString(NetPktGroup& group, char* text, unsigned int capacity);
void WriteString(NetPktGroup& group, const char* text, unsigned int capacity);

// FUNCTION: SWBF2 0x005d4690
unsigned int NetSetup::GetPassword()
{
    return NetSetup::mPasswordHash;
}

// FUNCTION: SWBF2 0x005d4b00
static bool IsPrivateIP(unsigned long addr)
{
    unsigned int ip = ntohl(addr);
    unsigned int b1 = ip >> 24;
    unsigned int b2 = (ip >> 16) & 0xff;
    return b1 == 10 || (b1 == 172 && b2 - 16 <= 15) ||
           (b1 == 192 && b2 == 168);
}

// FUNCTION: SWBF2 0x005d4b40
unsigned long GetPrivateIP()
{
    hostent* host = getlocalhost();
    if (!host)
    {
        return 0;
    }
    int index = 0;
    char* address;
    while ((address = host->h_addr_list[index]) != 0)
    {
        unsigned long ip = *(unsigned long*)address;
        if (IsPrivateIP(ip))
        {
            return ip;
        }
        ++index;
    }
    return 0;
}

int GetPrivateInterfaces(unsigned long* pulAddr, unsigned long* pulMask, int iMax)
{
    int iCount = 0;
    if (gUiDumpDir[0])
    {
        LOG(LogNet, Inform, "UiDump: refused interface list socket");
        return 0;
    }
    SOCKET uSocket = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (uSocket == INVALID_SOCKET)
    {
        return 0;
    }
    INTERFACE_INFO aInfo[64];
    DWORD dwBytes = 0;
    if (WSAIoctl(uSocket, SIO_GET_INTERFACE_LIST, 0, 0, aInfo, sizeof(aInfo), &dwBytes, 0, 0) == 0)
    {
        const int iInfoCount = (int)(dwBytes / sizeof(INTERFACE_INFO));
        for (int i = 0; i < iInfoCount; ++i)
        {
            const unsigned long ip = aInfo[i].iiAddress.AddressIn.sin_addr.s_addr;
            if (!(aInfo[i].iiFlags & IFF_UP) || !IsPrivateIP(ip))
            {
                continue;
            }
            if (iCount < iMax)
            {
                pulAddr[iCount] = ip;
                pulMask[iCount] = aInfo[i].iiNetmask.AddressIn.sin_addr.s_addr;
            }
            ++iCount;
        }
    }
    else
    {
        LOG(LogNet, Warning, "LAN interface list failed, error %d", WSAGetLastError());
    }
    closesocket(uSocket);
    return iCount;
}

// FUNCTION: SWBF2 0x005d5a40
bool PumpGalaxyMatchmaking()
{
    if (!gf::isInitialized())
    {
        return false;
    }
    ProcessGalaxyData();
    return !gf::checkError();
}

// FUNCTION: SWBF2 0x005d5a60
void NetAddr::GetAddr(NetSocketPeerRecord& out, NetKey*) const
{
    out.mGalaxyId = mGalaxyId;
    if (NetComm::IsLAN())
    {
        if (!hasPriv)
        {
            NetSocket::SetAddr(out, 0, 0);
            NetRejectCount(NET_REJECT_BAD_ADDR);
            return;
        }
        NetSocket::SetAddr(out, privAddr, privPort);
    }
}

// FUNCTION: SWBF2 0x005d5b70
bool IsSameNet(NetAddr& left, NetAddr& right)
{
    if (NetComm::IsLAN())
    {
        return true;
    }
    return left.mGalaxyId.value == right.mGalaxyId.value;
}

// FUNCTION: SWBF2 0x005d5bc0
void ReadSessionId(NetPktGroup& group, NetSessionId& session)
{
    unsigned __int64 bits;
    group.ReadBytes((char*)&bits, sizeof(bits));
    session.id = bits;
}

// FUNCTION: SWBF2 0x005d5bf0
void NetMatch::StartRegisterGame(bool)
{
    netMatchOperation = 0;
    if (NetComm::IsLAN())
    {
        if (!netLanRegisterState)
        {
            netDirectPort = NetSocket::OpenDirectSocket(true);
            NetAddr* addr = &NetSetupP::GetMyAddr();
            if (addr->hasPriv)
            {
                addr->privPort = NetComm::GetDirectPort();
                netLanRegisterState = 1;
                StartRegisterLanGame();
                netMatchOperation = 1;
            }
        }
        return;
    }
    if (!gf::isInitialized() || !GetGalaxyMatchmaking() || netEnteredLobbyId ||
        netLobbyRequestPending || netLobbyState)
    {
        return;
    }

    netMatchOperation = 1;
    galaxy::api::IMatchmaking* matchmaking = GetGalaxyMatchmaking();
    matchmaking->CreateLobby(2, NetSetup::GetMaxPlayers(), false, 2);
    if (!gf::checkError())
    {
        netLobbyState = 3;
        netLobbyRequestPending = true;
        netLeavingLobby = false;
        netCreatedLobbyId = 0;
        netEnteredLobbyId = 0;
    }
}

// FUNCTION: SWBF2 0x005d5e50
bool NetMatch::GetPlayerDataByAddress(const NetAddr&, int, FindGamePlayer&)
{
    return false;
}

// FUNCTION: SWBF2 0x005d5e60
bool NetMatch::PingServerByAddress(const NetAddr&)
{
    return gf::isInitialized() != 0;
}

// FUNCTION: SWBF2 0x005d5f00
int NetMatch::GetPercentDone()
{
    return NetMatch::IsDoneFindGames() ? 101 : updatePercent;
}

// FUNCTION: SWBF2 0x005d5f20
void __fastcall NetMatch::EndFindGames(bool clearMatchmaking)
{
    if (clearMatchmaking)
    {
        netMatchOperation = 0;
        if (netLanRegisterState != 2)
        {
            NetSocket::CloseDirectSocket();
            netDirectPort = 0;
        }
    }
    if (NetComm::IsLAN())
    {
        EndFindLanGames();
        return;
    }
    netLobbyState = 0;
}

// FUNCTION: SWBF2 0x005d5f70
void NetMatch::UpdateFindGames()
{
    if (NetComm::IsLAN())
    {
        UpdateFindLanGames();
    }
    else
    {
        PumpGalaxyMatchmaking();
    }
}

// FUNCTION: SWBF2 0x005d5f90
bool NetMatch::IsDoneFindGames()
{
    if (NetComm::IsLAN())
    {
        return false;
    }
    return netLobbyState == 2;
}

// FUNCTION: SWBF2 0x005d5fb0
void NetMatch::StartJoinGame(NetAddr& address, NetKey&)
{
    netMatchOperation = 2;
    if (NetComm::IsLAN())
    {
        NetAddr* addr = &NetSetupP::GetMyAddr();
        if (addr->hasPriv)
        {
            addr->privPort = NetComm::GetDirectPort();
        }
        else
        {
            __debugbreak();
        }
    }
    else if (gf::isInitialized())
    {
        galaxy::api::IMatchmaking* matchmaking = GetGalaxyMatchmaking();
        matchmaking->JoinLobby(address.mGalaxyId);
        if (gf::checkError())
        {
            return;
        }
        netLobbyState = 3;
        netConnectState = 0;
    }
    else
    {
        netLobbyState = 3;
        netConnectState = 0;
    }
    netEnteredLobbyId = 0;
    netCreatedLobbyId = 0;
}

// FUNCTION: SWBF2 0x005d6040
void NetMatch::EndJoinGame()
{
    netMatchOperation = 0;
    if (NetComm::IsLAN())
    {
        if (netLanRegisterState != 2)
        {
            NetSocket::CloseDirectSocket();
            netDirectPort = 0;
        }
    }
    else
    {
        netLobbyState = 0;
    }
    netEnteredLobbyId = 0;
}

// FUNCTION: SWBF2 0x005d60a0
bool NetMatch::StartConnect(NetAddr& address, NetKey& key, int destination)
{
    if (NetComm::IsLAN())
    {
        return true;
    }
    return false;
}

// FUNCTION: SWBF2 0x005d60b0
bool NetMatch::UpdateConnect(NetAddr&, NetKey&, int, int& connected)
{
    if (!NetComm::IsLAN())
    {
        bool hasLobby = netEnteredLobbyId != 0;
        connected = hasLobby ? 13 : JRR_CONNECTION_LOST;
        PumpGalaxyMatchmaking();
        if (netLobbyState != 3)
        {
            int state = netConnectState;
            switch (state)
            {
            case 0:
                break;
            case 1:
                connected = 11;
                break;
            case 2:
                connected = JRR_FULL;
                break;
            default:
                connected = 12;
                break;
            }
            return state == 0;
        }
    }
    else
    {
        connected = 13;
    }
    return true;
}

// FUNCTION: SWBF2 0x005d6150
void NetMatch::EndConnect(NetAddr&, NetKey&, int) {}

// FUNCTION: SWBF2 0x005d6160
void NetMatch::StartLogin(int iViewport, bool bArg2, char const* pcArg3, char const* pcArg4,
                char const* pcArg5, bool bArg6)
{
    if (gUiDumpDir[0])
    {
        netLoginFailureReason = 6;
        LOG(LogCore, Inform, "UiDump: refused Galaxy sign-in");
        return;
    }
    if (!gf::vendor::IsOn(gf::vendor::SERVICE_GALAXY))
    {
        netLoginFailureReason = 6;
        LOG(LogCore, Inform, "Galaxy login skipped: %s", gf::vendor::LobbyOffText(sizeof(void*) == 8));
        return;
    }
    if (!gf::isInitialized() && gf::initialize())
    {
        gGalaxyAuthListener = gf::Allocate<gf::GalaxyAuthListener>(iViewport);
        gGalaxyLobbyCreatedListener = gf::Allocate<gf::GalaxyLobbyCreatedListener>();
        gGalaxyLobbyLeftListener = gf::Allocate<gf::GalaxyLobbyLeftListener>();
        gGalaxyLobbyMemberStateListener = gf::Allocate<gf::GalaxyLobbyMemberStateListener>();
        gGalaxyLobbyEnteredListener = gf::Allocate<gf::GalaxyLobbyEnteredListener>();
        gGalaxyLobbyListListener = gf::Allocate<gf::GalaxyLobbyListListener>();
        gGalaxyLobbyDataListener = gf::Allocate<gf::GalaxyLobbyDataListener>();
        gGalaxyLobbyOwnerChangeListener = gf::Allocate<gf::GalaxyLobbyOwnerChangeListener>();
    }
    netLoginFailureReason = 0;
    if (!gf::isInitialized())
    {
        return;
    }

    galaxy::api::IUser* pUser = GetGalaxyUser();
    if (pUser->SignedIn() || netLoginPending)
    {
        return;
    }

    netLoginPending = true;
    NetMatch::SetLocalGSID(0);
    if (gf::_sap())
    {
        const char* pcPersonaName = gf::_sap()->GetPersonaName();
        char acTicket[256] = { 0 };
        const int iTicketSize = gf::_sap()->GetEncryptedAppTicket(acTicket, sizeof(acTicket));
        if (pcPersonaName && iTicketSize > 0)
        {
            pUser = GetGalaxyUser();
            pUser->SignInWithSteam(acTicket, iTicketSize, pcPersonaName);
            if (!gf::checkError())
            {
                return;
            }
        }
    }
    netLoginPending = false;
    netLoginFailureReason = 0;
}

// FUNCTION: SWBF2 0x005d6310
void NetMatch::SetNoCableError()
{
    int count = ++netNoCableCount;
    if (count > 4 && netLoginErrorLevel < 9)
    {
        NetSetup::SetErrorMode(true);
        bool link = NetComm::IsLAN();
        netLoginErrorLevel = 9;
        netLoginErrorMessage = "xlive.errors.nocable_syslink";
        if (!link)
        {
            netLoginErrorMessage = "xlive.errors.nocable";
        }
        return;
    }
}

// FUNCTION: SWBF2 0x005d6580
void NetMatch::SetLocalGSID(unsigned __int64 id)
{
    netLocalGSID = id;
    NetGame::SetPlayerGSID(0, id);
}

// FUNCTION: SWBF2 0x005d6710
void NetMatch::ClearGameError()
{
    gameErrorMsg = 0;
    gameErrorLvl = 0;
}

// FUNCTION: SWBF2 0x005d67f0
void __fastcall NetMatch::ReceiveLanRegisterPacket(NetPacket* packet, const void* source)
{
    if (netIsHost)
    {
        int sourceIp, sourcePort;
        NetSocket::GetAddr(source, sourceIp, sourcePort);
        NetSocket::SetBroadcastReplySource(sourceIp);
        HandleFindPacket(packet);
        NetSocket::SetBroadcastReplySource(0);
    }
    else
    {
        HandleFoundPacket(packet, source);
    }
}

// FUNCTION: SWBF2 0x005d72d0
void __fastcall HandleFindPacket(NetPacket* packet)
{
    if (netHandlingFindPacket)
    {
        packet->Free();
        return;
    }
    netHandlingFindPacket = true;
    if (packet->mData[2])
    {
        packet->Free();
        netHandlingFindPacket = false;
        return;
    }

    NetPktGroup group;
    group.Set(packet);
    group.BeginRead();
    unsigned int challenge = 0;
    unsigned int type;
    group.ReadBits(challenge, 32);
    group.ReadBits(type, 12);
    bool accepted = false;
    if (type == 1)
    {
        group.ReadBits(type, 2);
        accepted = archFilter == NET_ARCH_ANY || type == (unsigned int)archFilter;
    }
    packet->Free();
    if (accepted)
    {
        group.BeginWrite();
        group.WriteBits(challenge, 32);
        group.WriteBits(1, 12);
        group.WriteBits(NetComm::GetMyArch(), 2);
        WriteString(group, NetSetup::GetHostName(), 64);
        WriteString(group, NetSetup::GetGameType(), 64);
        if (NetComm::IsLAN())
        {
            group.WriteBits(0, 32);
            group.WriteBits(0, 32);
            group.WriteBits(NetComm::GetDirectPort(), 16);
        }
        group.WriteBits(NetSetup::GetMaxPlayers(), 6);
        group.WriteBits(NetSetup::GetNumPlayers(), 6);
        group.EndWrite();
        NetComm::Send(68, PKT_FOUND, group.pktPtr);
    }
    netHandlingFindPacket = false;
}

// FUNCTION: SWBF2 0x005d7450
void __fastcall HandleFoundPacket(NetPacket* packet, const void* source)
{
    NetPktGroup group;
    group.Set(packet);
    group.BeginRead();
    if ((unsigned char)packet->mData[2] == 1)
    {
        unsigned int sequence;
        group.ReadBits(sequence, 32);
        if (sequence == netLanQuerySequence)
        {
            unsigned int type;
            group.ReadBits(type, 12);
            if (type == 1)
            {
                group.ReadBits(type, 2);
                FindGameData data;
                ReadString(group, data.mName, 64);
                ReadString(group, data.mMapType, 32);
                NetAddr address;
                bool addressOk = true;
                NetKey key;

                NetSessionId session;
                if (NetComm::IsLAN())
                {
                    unsigned int bits;
                    group.ReadBits(bits, 32);
                    key.id = bits;
                    group.ReadBits(bits, 32);
                    group.ReadBits(bits, 16);
                    int sourceIp, sourcePort;
                    NetSocket::GetAddr(source, sourceIp, sourcePort);
                    address = NetAddr(NetSocket::GetBroadcastSourceAddr(sourceIp), bits, 0);
                    addressOk = address.hasPriv;
                }
                unsigned int maxPlayers, numPlayers;
                group.ReadBits(maxPlayers, 6);
                group.ReadBits(numPlayers, 6);
                data.mNumPlayers = numPlayers;
                data.mMaxPlayers = maxPlayers ? maxPlayers : NetWire::kMaxPlayers;
                data.mMapName[0] = 0;
                if (addressOk)
                {
                    NetSetupP::AddGame(address);
                    NetSetupP::UpdateGame(address, &key, &session, NetSetup::GetGameVersion(), data, 0);
                }
            }
        }
    }
    packet->Free();
}

// FUNCTION: SWBF2 0x005d7650
void UpdateFindLanGames()
{
    float now = NetComm::GetTime();
    if (now > netNextLanQueryTime)
    {
        ++netLanQueryCount;
        netNextLanQueryTime = now + 0.2f;
        NetPktGroup packet;
        packet.BeginWrite();
        packet.WriteBits(netLanQuerySequence, 32);
        packet.WriteBits(1, 12);
        packet.WriteBits(NetComm::GetMyArch(), 2);
        packet.EndWrite();
        NetComm::Send(68, PKT_FIND, packet.pktPtr);
    }
    for (NetPacket* packet = NetComm::Recv(PKT_FOUND, PKT_FIND);
         packet; packet = NetComm::Recv(PKT_FOUND, PKT_FIND))
    {
        HandleFoundPacket(packet, 0);
    }
}

// FUNCTION: SWBF2 0x005d7770
void NetMatch::HostGetAddr(NetAddr& address, NetAddr& output, int destination)
{
    unsigned __int64* peer = NetCommP::GetAddr(destination);
    if (NetComm::IsLAN())
    {
        int ip, port;
        NetSocket::GetAddr(peer, ip, port);
        if (IsPrivateIP(ip))
        {
            output.mGalaxyId = address.mGalaxyId;
            output.hasPriv = address.hasPriv;
            output.privAddr = ip;
            output.privPort = port;
        }
        else
        {
            output.mGalaxyId = address.mGalaxyId;
            output.hasPriv = false;
            output.privAddr = 0;
            output.privPort = 0;
            NetRejectCount(NET_REJECT_BAD_ADDR);
        }
        NetSetupP::GetMyAddr() = address;
    }
    else
    {
        output.mGalaxyId.value = *peer;
    }
}

// FUNCTION: SWBF2 0x005d7830
char* NetMatch::GetIPAddr()
{
    netLocalIPText[0] = 0;
    hostent* host = getlocalhost();
    if (host)
    {
        for (int i = 0; host->h_addr_list[i]; ++i)
        {
            inet_ntop(AF_INET, host->h_addr_list[i], netLocalIPText, sizeof(netLocalIPText));
        }
        JournalString(netLocalIPText, sizeof(netLocalIPText));
    }
    return netLocalIPText;
}

// FUNCTION: SWBF2 0x005d7890
void NetMatch::GetSessionId(NetSessionId& session)
{
    session.id = netCreatedLobbyId;
}

// FUNCTION: SWBF2 0x005d6370
char const* NetMatch::GetLoginOverrideName(int  )
{
    if (NetComm::IsLAN() || !gf::isInitialized())
    {
        return 0;
    }

    if (!netLoginOverrideName[0])
    {
        std::string sName;
        const char* pcName = 0;
        if (gf::_sap())
        {
            pcName = gf::_sap()->GetPersonaName();
        }
        if (!pcName)
        {
            galaxy::api::IFriends* pFriends = GetGalaxyFriends();
            pcName = pFriends->GetPersonaName();
        }
        sName = pcName;

        std::string sValid;
        utf8::replace_invalid(sName.begin(), sName.end(), std::back_inserter(sValid), '?');
        sName.clear();

        std::string::iterator it = sValid.begin();
        std::string::iterator end = sValid.end();
        while (it != end)
        {
            unsigned int cp = utf8::next(it, end);
            if (cp > 0x80)
            {
                cp = '?';
            }
            utf8::append(cp, std::back_inserter(sName));
        }

        memset(netLoginOverrideName, 0, sizeof(netLoginOverrideName));
        sName.copy(netLoginOverrideName, sizeof(netLoginOverrideName) - 1);
    }
    return netLoginOverrideName;
}

// FUNCTION: SWBF2 0x005d62b0
bool NetMatch::UpdateLogin(int iViewport)
{
    PumpGalaxyMatchmaking();
    return !netLoginPending;
}

// FUNCTION: SWBF2 0x005d5e00
void NetMatch::UpdateRegisterGame()
{
    if (NetComm::IsLAN())
    {
        if (netLanRegisterState)
        {
            UpdateRegisterLanGame();
        }
    }
    else
    {
        HandleQueryPackets();
        PumpGalaxyMatchmaking();
    }
}

// FUNCTION: SWBF2 0x005d62d0
bool NetMatch::IsLoginSuccessful(int  , bool  )
{
    if (!gf::isInitialized())
    {
        return false;
    }
    galaxy::api::IUser* pUser = GetGalaxyUser();
    return pUser->SignedIn();
}

// FUNCTION: SWBF2 0x005d62f0
bool NetMatch::UpdatePresence(bool  )
{
    return false;
}

// FUNCTION: SWBF2 0x005d6300
void NetMatch::GetLoginError(char const*& pcError, int& iSeverity)
{
    pcError = netLoginErrorMessage;
    iSeverity = netLoginErrorLevel;
}

// FUNCTION: SWBF2 0x005d65e0
void NetMatch::CancelLogin(int  , bool  )
{
    netLoginErrorMessage = 0;
    netLoginErrorLevel = 0;
    netNoCableCount = 0;
    if (gf::isInitialized())
    {
        galaxy::api::IFriends* pFriends = GetGalaxyFriends();
        pFriends->DeleteRichPresence("connect");
    }
    netLobbyState = 0;
    netCreatedLobbyId = 0;
    netEnteredLobbyId = 0;
    netConnectState = 0;
    netLoginPending = false;
    netLoginFailureReason = 0;
    netLobbyRequestPending = false;
    netLeavingLobby = false;
    updatePercent = 0;
}

// FUNCTION: SWBF2 0x005d6680
void NetMatch::GetGameError(char const*& pcError, int& iSeverity)
{
    pcError = gameErrorMsg;
    iSeverity = gameErrorLvl;
}

// GLOBAL: SWBF2 0x01e6504c
char const* gameErrorMsg;

// GLOBAL: SWBF2 0x01e65050
int gameErrorLvl;

// GLOBAL: SWBF2 0x01e64f08
int updatePercent;

// FUNCTION: SWBF2 0x005d5b00
void ReadAddr(NetPktGroup& group, NetAddr& address)
{
    unsigned __int64 publicId;
    group.ReadBytes((char*)&publicId, sizeof(publicId));
    address.mGalaxyId.value = publicId;
    unsigned int bits;
    group.ReadBits(bits, 1);
    address.hasPriv = bits != 0;
    if (address.hasPriv)
    {
        group.ReadBits(bits, 32);
        address.privAddr = bits;
        group.ReadBits(bits, 16);
        address.privPort = bits;
    }
}

// FUNCTION: SWBF2 0x005d7760
bool NetMatch::UpdateFindAddress()
{
    return true;
}

// FUNCTION: SWBF2 0x005d7820
void NetMatch::SetAddr(NetAddr& address, const NetSocketPeerRecord& peer)
{
    address.mGalaxyId = peer.mGalaxyId;
}

// FUNCTION: SWBF2 0x005d5ba0
void WriteSessionId(NetPktGroup& group, NetSessionId& session)
{
    unsigned __int64 bits = session.id;
    group.WriteBytes((const char*)&bits, sizeof(bits));
}

// FUNCTION: SWBF2 0x005d5aa0
void WriteAddr(NetPktGroup& group, NetAddr& address)
{
    unsigned __int64 publicId = address.mGalaxyId.value;
    group.WriteBytes((const char*)&publicId, sizeof(publicId));
    group.WriteBits(address.hasPriv ? 1 : 0, 1);
    if (address.hasPriv)
    {
        group.WriteBits((unsigned int)address.privAddr, 32);
        group.WriteBits((unsigned int)address.privPort, 16);
    }
}

// FUNCTION: SWBF2 0x005d7750
void NetMatch::EndFindAddress() {}

// FUNCTION: SWBF2 0x005d7810
void NetMatch::ClientGetAddr(NetAddr&) {}

// FUNCTION: SWBF2 0x005d6730
NetAddr::NetAddr(int addr, int port, int overridePort)
{
    mGalaxyId.value = 0;
    hasPriv = false;
    privAddr = 0;
    privPort = 0;
    if (!IsPrivateIP((unsigned long)addr))
    {
        NetRejectCount(NET_REJECT_BAD_ADDR);
        return;
    }
    privAddr = addr;
    privPort = overridePort ? overridePort : port;
    hasPriv = true;
}

// FUNCTION: SWBF2 0x005d7700
void NetMatch::StartFindAddress()
{
    if (NetComm::IsLAN())
    {
        NetAddr* addr = &NetSetupP::GetMyAddr();
        unsigned long ip = GetPrivateIP();
        addr->privAddr = ip;
        if (ip)
        {
            addr->mGalaxyId.value = 0;
            addr->hasPriv = true;
        }
    }
    else
    {
        NetAddr* addr = &NetSetupP::GetMyAddr();
        addr->hasPriv = false;
        addr->privAddr = 0;
        addr->privPort = 0;
    }
}

// FUNCTION: SWBF2 0x005d65b0
unsigned __int64 NetMatch::GetLocalGSID()
{
    return netLocalGSID;
}

// FUNCTION: SWBF2 0x005d78a0
void NetMatch::SetRegisterArchFilter()
{
    archFilter = NET_ARCH_ANY;
}

// FUNCTION: SWBF2 0x005d6770
void StartRegisterLanGame()
{
    netLobbyState = 0;
    netLobbyRequestPending = false;
    netLeavingLobby = false;
    netCreatedLobbyId = 0;
    netEnteredLobbyId = 0;
    NetSocket::OpenBroadcastSockets();
}

// FUNCTION: SWBF2 0x005d67b0
void EndRegisterLanGame()
{
    NetMatch::SetRegisterArchFilter();
    NetSocket::CloseBroadcastSockets();
}

// FUNCTION: SWBF2 0x005d67c0
void UpdateRegisterLanGame()
{
    NetPacket* packet;
    while ((packet = NetComm::Recv(PKT_FIND, PKT_FOUND)) != 0)
    {
        HandleFindPacket(packet);
    }
    HandleQueryPackets();
}

// FUNCTION: SWBF2 0x005d6690
void NetMatch::SetGameError(const char* message, int severity)
{
    extern const char* gameErrorMsg;
    extern int gameErrorLvl;
    gameErrorMsg = message;
    gameErrorLvl = severity;
    if (netInShell || severity < 6)
    {
        return;
    }
    GuiManager* gui = GuiManager::Instance();
    if (gui->IsErrorOpen())
    {
        gui->CloseError(false, true);
    }
    NetSetup::RequestQuit(0);
    ShellLoop::SetNetCableErrorOnEnter(gameErrorLvl, gameErrorMsg);
    gameErrorMsg = 0;
    gameErrorLvl = 0;
}

// FUNCTION: SWBF2 0x005d5cf0
void NetMatch::EndRegisterGame()
{
    if (NetComm::IsLAN())
    {
        EndRegisterLanGame();
        NetSocket::CloseDirectSocket();
        netDirectPort = 0;
        netLanRegisterState = 0;
        return;
    }
    if (!gf::isInitialized())
    {
        return;
    }
    if (netCreatedLobbyId)
    {
        galaxy::api::IMatchmaking* matchmaking = GetGalaxyMatchmaking();
        matchmaking->SetLobbyData(
            galaxy::api::GalaxyID(netCreatedLobbyId), "galaxy_lobby_cancelled", gf::utils::ToString(true));
    }
    if (netEnteredLobbyId)
    {
        galaxy::api::IMatchmaking* matchmaking = GetGalaxyMatchmaking();
        matchmaking->LeaveLobby(galaxy::api::GalaxyID(netEnteredLobbyId));
        netLeavingLobby = true;
    }
    netEnteredLobbyId = 0;
    netCreatedLobbyId = 0;
}

// FUNCTION: SWBF2 0x005d5e30
void NetMatch::ChangeRegisterGame()
{
}

// FUNCTION: SWBF2 0x005d5e40
void __cdecl NetMatch::ReceiveRegisterPacket(const char*  , int  , const void*  )
{
}

// FUNCTION: SWBF2 0x005d65c0
void NetMatch::HandleLoginError(bool)
{
    netLoginErrorMessage = 0;
    netLoginErrorLevel = 0;
    netNoCableCount = 0;
}

// FUNCTION: SWBF2 0x005d5f60
void NetMatch::PauseFindGames() {}

// FUNCTION: SWBF2 0x005d6810
static void StartFindLanGames()
{
    NetSocket::OpenBroadcastSockets();
    netNextLanQueryTime = 0.0f;
    netLanQueryCount = 0;
    netLanQuerySequence = netRandom.GetInt();
}

// FUNCTION: SWBF2 0x005d5e70
void NetMatch::StartFindGames(bool, FindType, const char*, NetSessionId* id)
{
    if (id)
    {
        netFindSessionId = id->id;
    }
    netMatchOperation = 2;
    if (NetComm::IsLAN())
    {
        if (!netDirectPort)
        {
            netDirectPort = NetSocket::OpenDirectSocket(false);
        }
        StartFindLanGames();
        return;
    }
    if (gf::isInitialized())
    {
        netLobbyState = 1;
        galaxy::api::IMatchmaking* matchmaking = GetGalaxyMatchmaking();
        matchmaking->AddRequestLobbyListStringFilter("galaxy_lobby_cancelled", "1", 1);
        matchmaking = GetGalaxyMatchmaking();
        matchmaking->RequestLobbyList(false);
    }
}

// FUNCTION: SWBF2 0x005d6090
void NetMatch::UpdateJoinGame()
{
    if (!NetComm::IsLAN())
    {
        PumpGalaxyMatchmaking();
    }
}

// FUNCTION: SWBF2 0x005d6860
void EndFindLanGames()
{
    NetSocket::CloseBroadcastSockets();
}

// GLOBAL: SWBF2 0x007ec514
unsigned int netLobbyPublishPumps = 5;

// FUNCTION: SWBF2 0x005d6880
static void HandleQueryPackets()
{
    if (NetComm::IsLAN())
    {
        NetPacket* pPkt;
        while ((pPkt = NetComm::Recv(PKT_QUERY, PKT_NONE)) != 0)
        {
            if (!NetGame::IsHost())
            {
                pPkt->Free();
                continue;
            }

            int iSrc = GetSrc(pPkt);
            NetPktGroup group;
            group.Set(pPkt);
            group.BeginRead();
            unsigned int uWord = 0;
            unsigned int uNibble = 0;
            unsigned int uNone;
            group.ReadBits(uNone, 1);
            if (!uNone)
            {
                group.ReadBits(uWord, 32);
                group.ReadBits(uNibble, 4);
            }
            pPkt->Free();

            int iReinf0 = Team::GetPtr(1) ? Team::GetPtr(1)->GetCurReinforcements() : 300;
            int iReinf1 = Team::GetPtr(2) ? Team::GetPtr(2)->GetCurReinforcements() : 300;
            int iPlaying = 0;
            for (int i = 0; i < 64; i++)
            {
                bool bPlaying = NetGame::IsPlaying(i, false);
                if (!NetGame::IsClient())
                {
                    bPlaying |= NetGame::IsPlayingNext(i);
                }
                if (bPlaying)
                {
                    iPlaying++;
                }
            }
            unsigned char u8Turns = PlayerProfile::GetCurProfile()->mOnlineOptions.mu8TurnsPerSecond;

            group.BeginWrite();
            group.WriteBits(uWord, 32);
            group.WriteBits(uNibble, 4);
            WriteString(group, NetSetup::GetHostName(), 64);
            WriteString(group, NetSetup::GetGameType(), 64);
            WriteString(group, GetNextMissionForLobby(), 64);
            group.WriteBits(netAutoAim != 0, 1);
            group.WriteBits(netAutoAssignTeams != 0, 1);
            group.WriteBits(netTeamDamage != 0, 1);
            group.WriteBits(NetSetup::mPasswordHash != 0, 1);
            group.WriteBits(netNumBots, 8);
            group.WriteBits(iReinf0, 11);
            group.WriteBits(iReinf1, 11);
            group.WriteBits(iPlaying, 7);
            group.WriteBits(netPlayerLimit, 7);
            group.WriteBits(1, 3);
            group.WriteBits(u8Turns, 8);
            group.WriteBits(netMinPlayersToAutoLaunchDedicated, 7);
            group.WriteBits(PlayerPrefs::mAllUserPrefs[0].mDifficulty, 2);
            group.WriteBits(netShowNames != 0, 1);
            group.WriteBits(gSpawnInvicibility, 6);
            group.WriteBits(netHeroesEnabled != 0, 1);
            if (netHeroesEnabled)
            {
                group.WriteBits(netHeroRuleUnlock, 4);
                group.WriteBits(netHeroRuleUnlockVal, 8);
                group.WriteBits(netHeroRuleTeam, 3);
                group.WriteBits(netHeroRulePlayer, 4);
                group.WriteBits(netHeroRuleRespawn, 2);
                group.WriteBits(netHeroRuleRespawnVal, 10);
            }
            group.EndWrite();
            NetComm::Send(iSrc, PKT_QUERY_RESPONSE, group.pktPtr);
        }
        return;
    }

    if (!NetGame::IsHost() || netCreatedLobbyId == 0)
    {
        return;
    }

    if (netLobbyPublishPumps >= 5)
    {
        netLobbyPublishPumps = 0;
        galaxy::api::IMatchmaking* matchmaking;
        matchmaking = GetGalaxyMatchmaking();
        matchmaking->SetLobbyData(
            galaxy::api::GalaxyID(netCreatedLobbyId), "fgd_str_host_name", NetSetup::GetHostName());
        matchmaking = GetGalaxyMatchmaking();
        matchmaking->SetLobbyData(
            galaxy::api::GalaxyID(netCreatedLobbyId), "fgd_str_game_type", NetSetup::GetGameType());
        matchmaking = GetGalaxyMatchmaking();
        matchmaking->SetLobbyData(
            galaxy::api::GalaxyID(netCreatedLobbyId), "fgd_str_map_name", GetNextMissionForLobby());
        matchmaking = GetGalaxyMatchmaking();
        matchmaking->SetLobbyData(
            galaxy::api::GalaxyID(netCreatedLobbyId), "fgr_bool_netAutoAim", gf::utils::ToString(netAutoAim));
        matchmaking = GetGalaxyMatchmaking();
        matchmaking->SetLobbyData(
            galaxy::api::GalaxyID(netCreatedLobbyId), "fgr_bool_netAutoAssignTeams", gf::utils::ToString(netAutoAssignTeams));
        matchmaking = GetGalaxyMatchmaking();
        matchmaking->SetLobbyData(
            galaxy::api::GalaxyID(netCreatedLobbyId), "fgr_bool_netTeamDamage", gf::utils::ToString(netTeamDamage));
        matchmaking = GetGalaxyMatchmaking();
        matchmaking->SetLobbyData(
            galaxy::api::GalaxyID(netCreatedLobbyId), "fgd_bool_has_password", gf::utils::ToString(NetSetup::mPasswordHash != 0));
        if (NetSetup::mPasswordHash)
        {
            matchmaking = GetGalaxyMatchmaking();
            matchmaking->SetLobbyData(
            galaxy::api::GalaxyID(netCreatedLobbyId), "galaxy_lobby_password", GetEncodedLobbyPassword());
        }

        int iReinf0 = Team::GetPtr(1) ? Team::GetPtr(1)->GetCurReinforcements() : 300;
        int iReinf1 = Team::GetPtr(2) ? Team::GetPtr(2)->GetCurReinforcements() : 300;
        int iPlaying = 0;
        for (int i = 0; i < 64; i++)
        {
            bool bPlaying = NetGame::IsPlaying(i, false);
            if (!NetGame::IsClient())
            {
                bPlaying |= NetGame::IsPlayingNext(i);
            }
            if (bPlaying)
            {
                iPlaying++;
            }
        }
        matchmaking = GetGalaxyMatchmaking();
        matchmaking->SetLobbyData(
            galaxy::api::GalaxyID(netCreatedLobbyId), "fgr_int_netNumBots", gf::utils::ToString(netNumBots));
        matchmaking = GetGalaxyMatchmaking();
        matchmaking->SetLobbyData(
            galaxy::api::GalaxyID(netCreatedLobbyId), "fgr_int_r0", gf::utils::ToString(iReinf0));
        matchmaking = GetGalaxyMatchmaking();
        matchmaking->SetLobbyData(
            galaxy::api::GalaxyID(netCreatedLobbyId), "fgr_int_r1", gf::utils::ToString(iReinf1));
        matchmaking = GetGalaxyMatchmaking();
        matchmaking->SetLobbyData(
            galaxy::api::GalaxyID(netCreatedLobbyId), "fgd_int_numPlayers", gf::utils::ToString(iPlaying));
        matchmaking = GetGalaxyMatchmaking();
        matchmaking->SetLobbyData(
            galaxy::api::GalaxyID(netCreatedLobbyId), "fgd_int_netPlayerLimit", gf::utils::ToString(netPlayerLimit));
        unsigned char u8Turns = PlayerProfile::GetCurProfile()->mOnlineOptions.mu8TurnsPerSecond;
        matchmaking = GetGalaxyMatchmaking();
        matchmaking->SetLobbyData(
            galaxy::api::GalaxyID(netCreatedLobbyId), "fgd_int_serverType", gf::utils::ToString(1));
        matchmaking = GetGalaxyMatchmaking();
        matchmaking->SetLobbyData(
            galaxy::api::GalaxyID(netCreatedLobbyId), "fgd_int_turns_per_second", gf::utils::ToString((int)u8Turns));
        matchmaking = GetGalaxyMatchmaking();
        matchmaking->SetLobbyData(
            galaxy::api::GalaxyID(netCreatedLobbyId), "fgr_int_netMinPlayersToAutoLaunchDedicated", gf::utils::ToString(netMinPlayersToAutoLaunchDedicated));
        matchmaking = GetGalaxyMatchmaking();
        matchmaking->SetLobbyData(
            galaxy::api::GalaxyID(netCreatedLobbyId), "fgr_int_mDifficulty", gf::utils::ToString(PlayerPrefs::mAllUserPrefs[0].mDifficulty));
        matchmaking = GetGalaxyMatchmaking();
        matchmaking->SetLobbyData(
            galaxy::api::GalaxyID(netCreatedLobbyId), "fgr_int_netShowNames", gf::utils::ToString(netShowNames));
        matchmaking = GetGalaxyMatchmaking();
        matchmaking->SetLobbyData(
            galaxy::api::GalaxyID(netCreatedLobbyId), "fgr_int_gSpawnInvicibility", gf::utils::ToString(gSpawnInvicibility));
        matchmaking = GetGalaxyMatchmaking();
        matchmaking->SetLobbyData(
            galaxy::api::GalaxyID(netCreatedLobbyId), "fgr_int_netHeroesEnabled", gf::utils::ToString(netHeroesEnabled));
        if (netHeroesEnabled)
        {
            matchmaking = GetGalaxyMatchmaking();
            matchmaking->SetLobbyData(
            galaxy::api::GalaxyID(netCreatedLobbyId), "fgr_uint_netHeroRuleUnlock", gf::utils::ToString((unsigned int)netHeroRuleUnlock));
            matchmaking = GetGalaxyMatchmaking();
            matchmaking->SetLobbyData(
            galaxy::api::GalaxyID(netCreatedLobbyId), "fgr_int_netHeroRuleUnlockVal", gf::utils::ToString(netHeroRuleUnlockVal));
            matchmaking = GetGalaxyMatchmaking();
            matchmaking->SetLobbyData(
            galaxy::api::GalaxyID(netCreatedLobbyId), "fgr_uint_netHeroRuleTeam", gf::utils::ToString((unsigned int)netHeroRuleTeam));
            matchmaking = GetGalaxyMatchmaking();
            matchmaking->SetLobbyData(
            galaxy::api::GalaxyID(netCreatedLobbyId), "fgr_uint_netHeroRulePlayer", gf::utils::ToString((unsigned int)netHeroRulePlayer));
            matchmaking = GetGalaxyMatchmaking();
            matchmaking->SetLobbyData(
            galaxy::api::GalaxyID(netCreatedLobbyId), "fgr_uint_netHeroRuleRespawn", gf::utils::ToString((unsigned int)netHeroRuleRespawn));
            matchmaking = GetGalaxyMatchmaking();
            matchmaking->SetLobbyData(
            galaxy::api::GalaxyID(netCreatedLobbyId), "fgr_uint_netHeroRuleRespawnVal", gf::utils::ToString((unsigned int)netHeroRuleRespawnVal));
        }
        matchmaking = GetGalaxyMatchmaking();
        matchmaking->SetLobbyData(
            galaxy::api::GalaxyID(netCreatedLobbyId), "galaxy_revision", gf::utils::ToString(1u));
        matchmaking = GetGalaxyMatchmaking();
        matchmaking->SetLobbyData(
            galaxy::api::GalaxyID(netCreatedLobbyId), "galaxy_lobby_cancelled", gf::utils::ToString(false));

        galaxy::api::IMatchmaking* pMatchmaking = GetGalaxyMatchmaking();
        pMatchmaking->SetLobbyJoinable(galaxy::api::GalaxyID(netCreatedLobbyId), true);
    }
    netLobbyPublishPumps++;
}

