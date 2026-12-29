// SPDX-License-Identifier: GPL-3.0-or-later
// One table per language, in the shape Longshot's own menu uses
// (gpu/vk/menu_i18n.h): {"English", "its text"}. Machine-made at first, so a
// speaker's correction is one line. The tab builds a few lines around a number
// or a name ("Hosting: 3 players", "Join Saria again"): those match by their
// ends (Around, below), as the menu's own lines with printf conversions do.
//
// Which strings hit which table: everything the module draws itself -- the
// tab's strip name, its rows, the help box, the gold line, the notes, the
// plain status lines of Host and Join, the title screen's prompt, the chat
// box's placeholder, the cheats panel's header, the player list's cells --
// goes through Tr() here. Texts Hookshot itself draws (the prompt strip's
// "Choose", "Tabs", "Close"; a toggle's Off and On; the invalidity of a
// table line) are looked up by Hookshot's own menu_i18n table first, since
// gpu/vk/vk_ui.h passes every string it draws through i18n::tr(). The lines
// this table does not know stay English.
#include "coop_i18n.h"
#include "coop_game_setting.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>
#include <sstream>
#include <string>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#endif

namespace CoopI18n {
namespace {

// ---------------------------------------------------------------------------
// Simplified Chinese.

constexpr Entry kzh_Hans[] = {
    // ---- The tab and its pages -------------------------------------------
    {"Multiplayer", "联机"},
    {"Host a game", "创建房间"},
    {"Join a game", "加入房间"},
    {"Local co-op", "本地双人"},
    {"Settings", "设置"},
    {"Commands", "命令"},

    // ---- The rows' names and values --------------------------------------
    {"Hosting", "房间已开"},
    {"Starting...", "启动中…"},
    {"Joined", "已加入"},
    {"Joining...", "加入中…"},
    {"Copy", "复制"},
    {"Paste", "粘贴"},
    {"Same network or VPN", "同一网络或 VPN"},
    {"Stop hosting", "停止房间"},
    {"Start hosting", "创建房间"},
    {"Stop", "停止"},
    {"Start", "开始"},
    {"Press again to confirm", "再按一次确认"},
    {"Players", "人数"},
    {"Chat", "聊天"},
    {"Let in", "放行"},
    {"Banned players", "封禁名单"},
    {"Villain rules", "反派规则"},
    {"Game settings", "游戏设置"},
    {"Your player", "你的角色"},
    {"Copy your answer code", "复制你的应答码"},
    {"Leave the game", "离开房间"},
    {"Leave", "离开"},
    {"Join", "加入"},
    {"Clear", "清空"},
    {"Open the chat", "打开聊天"},
    {"Your name", "你的名字"},
    {"Link's look", "林克外观"},
    {"By player number", "按玩家编号"},
    {"Players when you host", "开房人数"},
    {"Proximity voice chat", "附近语音"},
    {"Off", "关闭"},
    {"On", "开启"},

    // ---- Bottom prompts the module hands over ----------------------------
    // (Hookshot looks the ones it draws itself up too; these cover the module's
    // own page words, which reach the strip through HosCoopMenuPage.)
    {"Open", "打开"},
    {"Type", "输入"},
    {"Choose", "执行"},
    {"Change", "更改"},
    {"Back", "返回"},
    {"Close", "关闭"},
    {"Done", "完成"},
    {"Cancel", "取消"},

    // ---- The pages' help -------------------------------------------------
    {"You are hosting. To join a friend's game, stop yours first: Host a game, then Stop hosting.",
     "你正在开房。想加入朋友的房间，先停止自己的：创建房间 → 停止房间。"},
    {"Two players on this PC.", "同一台电脑两人游玩。"},
    {"The chat's commands, and the key that opens the chat.", "聊天命令，以及打开聊天的按键。"},
    {"When a friend's game shows an answer code: copy the code they send, then press this.",
     "仅当朋友的游戏显示「应答码」（他被路由器挡住）时：复制他发来的码，再按这里。"},
    {"For friends in the same house, on your home network: copies one line with this PC's address. They paste it in Join a game instead of the code.",
     "给同屋、同一家庭网络的朋友：复制含本机地址的一行，他在「加入房间」粘贴这一行而不是邀请码。"},
    {"Ends your game for everyone in it.", "结束房间，所有人都退出。"},
    {"Starts a game on this PC and makes a code for your friends.", "在本机开房并生成邀请码。"},
    {"The most players in your game, you included.", "房间人数上限（含你自己）。"},
    {"Your friend's router blocks the way in: send them this answer code (it is copied "
     "already); they paste it on their Host page.",
     "朋友的路由器挡住了入口：把这个应答码发给他（已复制），他在「创建房间」页粘贴。"},
    {"Leaves your friend's game. Their game goes on without you.", "离开朋友的房间，他的房间继续。"},
    {"Joins the last game you were in, with the same code. It works while your friend is still "
     "hosting that game.",
     "用同一邀请码回到上次的房间（朋友仍在开房时有效）。"},
    {"Joins your friend's game.", "加入朋友的房间。"},
    {"Split screen (experimental): two games.", "分屏（实验性）：两个游戏"},
    {"1. Two kits (or Nucleus), started once.", "1. 两个套件，各先启动一次"},
    {"3. Host in one game, Join in the other.", "3. 一个创建房间，另一个加入"},

    // ---- The Commands page -----------------------------------------------
    {"Lists the other players, with their numbers.", "列出其他玩家及编号。"},
    {"The same as /teleport.", "同 /teleport。"},
    {"Says whether players can hurt each other (PvP) in this game.", "查看本房间是否允许玩家互相伤害（PvP）。"},
    {"The host only: lets players hurt each other, or stops it, for everyone.",
     "仅房主：为所有人开启或关闭玩家互相伤害。"},

    // ---- The Settings page ----------------------------------------------
    {"The name the other players see: 1 to 16 characters.",
     "其他玩家看到的名字：1 到 16 个字符。"},
    {"The colour of your Link's tunic and cap. By player number: each their own.",
     "你的林克衣服和帽子的颜色（你和别人看到的）。按玩家编号：每人一个颜色。"},
    {"The most players in a game you host, you included.", "你开房时的人数上限（含你自己）。"},
    {"Talk with players near your Link; farther away is quieter. Off: no voices at all.",
     "用麦克风和靠近你的玩家说话；距离越远声音越小。关闭：不收也不发。"},

    // ---- Notes, the gold line, the banner --------------------------------
    {"Your name: 1 to 16 characters. It was not changed.", "名字需 1 到 16 个字符，未修改。"},
    {"Co-op is on", "联机已开启"},
    {"Starting your game...", "正在创建房间…"},
    {"Hosting: waiting for friends", "房间已开：等待朋友加入"},
    {"In a friend's game", "已在朋友房间"},
    {"Not now.", "现在不行。"},
    {"To host or join another game, start the game again.", "要另开或加入其他房间，请重开游戏。"},

    // ---- Notes from the tab's own actions -------------------------------
    {"Co-op is on already in this game: stop it first, or start the game again.",
     "本局联机已经在跑了：先停止，或者重开游戏。"},
    {"Co-op stopped. You play on alone.", "联机已停止，你独自游玩。"},
    {"The server is not running yet.", "服务器还没起来。"},
    {"Your clipboard is empty: copy your friend's answer code first, then press this again.",
     "剪贴板是空的：请先复制朋友发来的应答码，再按一次这里。"},
    {"That answer code could not be used: host again and ask your friend to join again.", "这个应答码用不了：请重新开房，并让朋友重新加入。"},
    {"The clipboard could not be used: write the code down instead.", "剪贴板用不了：请把码记下来。"},
    {"answer code taken: connecting to your friend", "已接受应答码：正在连接朋友"},
    {"Connected!", "已连接！"},
    {"A settings file could not be written.", "有一个设置文件写不进去。"},
    {"No co-op kit found with this game: only your name was saved (coop.ini).",
     "这个游戏旁边没找到联机套件：只保存了你的名字（coop.ini）。"},
    {"Saved. Co-op is on: some settings count the next time you host or join.",
     "已保存。本局联机在跑：部分设置下次开房/加入时才生效。"},
    {"Saved. Your new name counts now.", "已保存。新名字现在就生效。"},
    {"Link wears it when this menu closes.", "关闭此菜单后林克就会换上。"},

    // ---- Lines built around a code, a name or a number -------------------
    // Tr()'s shapes fill in the middle where the {} is: "Hosting: 3 players"
    // is looked up as "Hosting: {} players". A middle that is a word of the
    // table too ("invite code", "hosting") is translated with it.
    {"No {} yet.", "还没有{}。"},
    {"Copied: {}", "已复制：{}"},
    {"Join {} again", "再次加入 {}"},
    {"Hosting: {} players", "房间中：{} 人"},
    {"Co-op is on: {} players", "联机已开启：{} 人"},
    {"{} friend(s) joined.", "{} 位朋友已加入。"},
    {"Friends on your {} paste this line in Join (address and password):",
     "同属{}的朋友把这一行粘贴到「加入房间」（地址+密码）："},
    {"Friends on your {} paste this line in Join (no password needed):",
     "同属{}的朋友把这一行粘贴到「加入房间」（不需要密码）："},
    {"Getting {}'s save...", "正在获取 {} 的存档…"},
    {"Loading {}'s save...", "正在载入 {} 的存档…"},
    {"{}'s save is not here yet (it still loads by itself if it comes): Continue plays your own save, New Game starts a new one.",
     "{} 的存档还没到（到了仍会自动载入）：继续游戏用自己的存档，新游戏开一个新的。"},
    {"{} has no save yet: New Game starts one, Continue plays your own.",
     "{} 还没有存档：新游戏开一个，继续游戏用自己的。"},
    {"Press Continue to play {}'s save.", "按「继续游戏」玩 {} 的存档。"},
    {"invite code", "邀请码"},
    {"answer code", "应答码"},
    {"No Heroes vs Villains setup yet.", "还没有英雄对反派设置。"},

    // ---- Host's and Join's plain status (PlainStatus) --------------------
    {"That answer code didn't work: ask your friend to copy it again.",
     "这个应答码无效：请朋友再复制一次。"},
    {"Your code for friends is still:", "给朋友的邀请码仍是："},
    {"That code is not right.", "这个码不对。"},
    {"Ask your friend to copy their code again and send it to you.",
     "请朋友再复制一次他的码发给你。"},
    {"Another co-op window is already open on this PC.", "这台电脑上已经开着一个联机窗口。"},
    {"Close it (or restart the PC), then press Host again.",
     "关掉它（或重启电脑），再按一次「创建房间」。"},
    {"Close it (or restart the PC), then press Join again.",
     "关掉它（或重启电脑），再按一次「加入房间」。"},
    {"Co-op could not start.", "联机没能启动。"},
    {"Check that this PC is online, then try again. If it keeps failing, restart the game.",
     "先确认这台电脑联网，再试一次。一直失败就重启游戏。"},
    {"Your name is too long.", "你的名字太长。"},
    {"Not hosted: a line in coop-options.ini is wrong.", "没有开房：coop-options.ini 里有一行写错了。"},
    {"Fix server_allow or server_bind there, then Host again.", "改好其中的 server_allow 或 server_bind，然后重新开房。"},
    {"Not hosted: server_bind's address is not on this PC.", "没有开房：server_bind 的地址不在这台电脑上。"},
    {"Start your VPN, or fix that line, then Host again.", "打开 VPN 或改好那一行，然后重新开房。"},
    {"Not hosted: server_allow or server_bind is set.", "没有开房：设置了 server_allow 或 server_bind。"},
    {"Host a private game, or remove those lines.", "请开私人房间，或删掉那几行。"},
    {"It is copied: paste it into your chat with them (Ctrl+V).",
     "已复制：粘贴到和朋友的聊天里（Ctrl+V）。"},
    {"No code could be made: your internet connection blocks it.",
     "生成不了邀请码：你的网络挡住了。"},
    {"Friends on the same home network or VPN can still join.",
     "同屋或同一 VPN 的朋友仍然能加入。"},
    {"Only this PC can join.", "只有这台电脑能加入。"},
    {"Your router may block friends: if so, turn on UPnP in its settings.",
     "路由器可能挡住朋友：可在其设置里打开 UPnP。"},
    {"Hosting did not start.", "房间没有开起来。"},
    {"Check that this PC is online, then press Host again.",
     "先确认这台电脑联网，再按一次「创建房间」。"},
    {"Steam friends only needs Steam: turn on Settings > Use Steam (and the Steam link next to the co-op module).",
     "「仅限 Steam 好友」需要 Steam：在设置里打开 Use Steam（并把 Steam link 放在联机模块旁边）。"},
    {"Steam friends only needs the Steam link.", "「仅限 Steam 好友」需要 Steam link。"},
    {"Steam: the Steam link ended.", "Steam：Steam link 已结束运行。"},
    {"Your friend's router blocks the way in.", "朋友的路由器挡住了入口。"},
    {"Send your friend this answer code; they press \"Paste answer code\" on their Host page:",
     "把这个应答码发给朋友，让他在「创建房间」页按「粘贴应答码」："},
    // Row 209: still no way in after the helper's wait
    {"Or ask them to turn on UPnP in their router's settings and host again.",
     "或者请他打开路由器的 UPnP 再开一次房。"},
    {"Connected! Choose your file and play.", "已连接！选择存档开始玩。"},
    {"Your friend could not be reached.", "联系不上你的朋友。"},
    {"Check that they are hosting right now and that the code is their newest one.",
     "确认他此刻正在开房，而且这个码是他最新的。"},

    // ---- Same network or VPN (LanLines) ----------------------------------
    {"No home-network or VPN address was found on this PC.",
     "这台电脑上没找到内网或 VPN 地址。"},
    {"On a VPN? Start your VPN program (Radmin VPN, Hamachi), then press this again.",
     "在用 VPN？先启动 VPN 程序（Radmin VPN、Hamachi），再按一次这里。"},
    {"Type it into your chat with them, exactly as it is.",
     "原样敲进和朋友的聊天里。"},
    {"If that does not work, try another of this PC's addresses in its place:", "如果不行，换用本机的另一个地址："},
    {"If Windows asks about the firewall, allow the game on private networks.",
     "如果 Windows 问防火墙，允许游戏在专用网络上通行。"},
    {"home network", "内网"},

    // ---- Join's checks, and the host's save at the title -----------------
    {"Paste or type the invite code your host sent you first.",
     "请先粘贴或输入房主发来的邀请码。"},
    {"That invite code is not right; ask the host to copy it again.",
     "这个邀请码不对：请房主再复制一次。"},
    {"The join password after the address: no spaces, at most 128 characters.",
     "地址后面的加入密码：不能有空格，最多 128 个字符。"},
    {"That is not an invite code or a server address.", "这不是邀请码，也不是服务器地址。"},

    // ---- The title screen's prompt ---------------------------------------
    {"Multiplayer: {}", "联机：{}"},
    {"hosting", "开房中"},
    {"joining", "加入中"},
    {"joined", "已加入"},

    // ---- The chat box and the player list --------------------------------
    {"Say something (Enter sends, Esc closes)", "说点什么（回车发送，Esc 关闭）"},
    {"Player", "玩家"},
    {"State", "状态"},
    {"Ping", "延迟"},
    {"Place", "地点"},
    {"Scene", "场景"},
    {" (you)", "（你）"},
    {" (host)", "（房主）"},
    {"Player list", "玩家列表"},
    {"?", "?"},

    // ---- The cheats panel ------------------------------------------------
    {"Co-op item cheats (debug): a click or Enter gives, F8 or Esc closes",
     "联机物品作弊（调试）：点击或回车给予，F8 或 Esc 关闭"},
    {"Find: ", "查找："},
    {"Quick gifts (type to find any item flag):", "快捷礼物（输入可查找任意物品标记）："},
    {"Item flags with that in the name:", "名字里含该字串的物品标记："},
    {"(none)", "（无）"},
    {"Gold Skulltula token (+1)", "金骷髅徽章（+1）"},
    {"Heart piece (+1, count only, no heart shown)", "心之碎片（+1，只计数，不显示心）"},
    {"Heart container (+1 heart)", "心之容器（+1 颗心）"},
    {"Small key, Forest Temple (+1)", "小钥匙，森之神殿（+1）"},
    {"Hookshot", "钩索"},
    {"Song of Storms", "暴风之歌"},

    // ---- 0.11: the rows and lines added since (pr224 merge) -------------
    {"Same network", "同一网络"},
    {"For friends on a VPN with you (Radmin VPN, Hamachi, ZeroTier, Tailscale, WireGuard): copies one line with this PC's VPN address. They paste it in Join a game instead of the code.",
     "给同一 VPN 的朋友：复制含你 VPN 地址的一行，他在「加入房间」粘贴它（不是邀请码）。"},
    {"Customize Link", "自定义林克"},
    {"Chat key", "聊天键"},
    {"The key that opens the chat box in the game. Off: no chat box.", "游戏中打开聊天框的键。关闭：没有聊天框。"},
    {"Chat background", "聊天背景"},
    {"On: a dark band behind the chat text, easier to read on snow. Only on your screen.", "开启：聊天文字后有深色底，在雪地上更易读。只在你的屏幕上。"},
    {"Controller", "手柄"},
    {"Which controller this game reads: all (window in front), one (any time) or none.",
     "本游戏读取哪个手柄：全部（窗口在前台时）、其中一个（后台也读），或不读。"},
    {"Keyboard and mouse", "键盘和鼠标"},
    {"Keyboard and mouse: only with this window in front, also in background, or off.",
     "窗口在前台：仅本游戏在前台时键鼠有效。后台也有效：其他窗口后面按键也算。关闭：都不用。"},
    {"Show players on map", "在地图上显示玩家"},
    {"Arrows for the other players on the minimap and the Map page, not the world map.",
     "其他玩家以自己颜色的箭头显示在小地图和地图页上（世界地图不显示）。关闭：不显示。"},
    {"Names on map", "地图上的名字"},
    {"Each player's name beside their arrow on the maps. Off: the arrows only.", "地图上每个箭头旁显示玩家名字。关闭：只显示箭头。"},
    {"Party health", "队友血量"},
    {"Hearts", "红心"},
    {"Bar", "血条"},
    {"The other players' health at the left of the screen: rows of hearts, or a small bar each.", "屏幕左侧其他玩家的血量显示方式：多排红心，或每人一条小血条。你自己的红心不变。"},
    {"No home-network address was found on this PC.", "这台电脑上没找到家庭网络地址。"},
    {"No VPN found.", "没找到 VPN。"},
    {"Using one (Radmin VPN, Hamachi, ZeroTier, Tailscale, WireGuard)? Start it, then press this again.",
     "在用 VPN（Radmin VPN、Hamachi、ZeroTier、Tailscale、WireGuard）？先启动它，再按一次这里。"},
    {"Host a game first: a friend's answer code is pasted while you host.", "请先开房：朋友的应答码要在开房时粘贴。"},
    {"No co-op kit found with this game: the choice counts until the game closes.", "这个游戏旁边没找到联机套件：这个选择到游戏关闭前有效。"},
    {"A settings file could not be written: the choice counts until the game closes.", "有一个设置文件写不进去：这个选择到游戏关闭前有效。"},
    {"The clipboard could not be read (another program had it open): press this again.", "剪贴板读不了（被别的程序占用）：再按一次这里。"},
    {"That is your own invite code: copy the answer code your friend sends back to you.", "这是你自己的邀请码：要复制的是朋友回传给你的那个。"},
    {"Getting {}'s save: it loads by itself when it is here...", "正在获取 {} 的存档：到了会自动载入…"},
    {"{}'s game ended before the save came: Continue plays your own save, New Game starts a new one.",
     "{} 的游戏在存档送到前结束了：继续游戏用自己的存档，新游戏开一个新的。"},
    {"Host save loading, don't load a save.", "房主存档载入中，先别载入存档。"},
    {"Success, load any save.", "成功，载入任意存档。"},
    {"Success, load any save for changes to occur.", "成功，载入任意存档以生效。"},
    {"You joined with a file loaded: the host's save is coming. To play from the host's progress, go back to the "
     "title and load a save once the chat says Success.",
     "你在已载入存档时加入：房主的存档正在传来。要从房主的进度游玩，请回到标题画面，等聊天栏显示“成功”后再载入存档。"},
    {"That save loaded before the host's save was in: go back to the title and load a save after Success.",
     "这个存档在房主存档送到前就载入了：回到标题画面，等「成功」后再载入存档。"},
    {"The host's save did not come: play on, or join again to get it.", "房主的存档没有送到：继续玩，或重新加入来获取。"},
    {"The host has no save yet: New Game starts one, Continue plays your own.", "房主还没有存档：新游戏开一个，继续游戏用自己的。"},
    {"Getting {}'s save: don't load a save yet...", "正在获取 {} 的存档：先别载入存档…"},
    {"{}'s save is in: load any save.", "{} 的存档已到：载入任意存档。"},
    {"{}'s save is not here yet (the chat says Success when it is): Continue plays your own save, New Game starts a new one.",
     "{} 的存档还没到（到了聊天会显示「成功」）：继续游戏用自己的存档，新游戏开一个新的。"},

    // ---- The Lobby and Mods tabs (0.11) --------------------------------
    {"Lobby", "大厅"},
    {"Mods", "模组"},
    {"Once this game is in the session,", "这局进了游戏后，"},
    {"the players show here.", "玩家会显示在这里。"},
    {"Load your file to play:", "载入存档才能玩："},
    {"the others see you once you do.", "载入之后其他玩家才看得到你。"},
    {"Co-op is starting...", "联机正在启动…"},
    // Row 208: the Lobby tab while this game is not in the session yet
    {"The host has to let you in.", "房主需要让你进入。"},
    {"They answer with /allow in their chat. This page joins by itself once they do.", "房主在聊天里输入 /allow 回应。回应后这里会自动加入。"},
    // (design-host-approval-unanswered P2: the held join's clock, m:ss)
    {"The host has not answered yet ({}).", "房主还没有回应（{}）。"},
    {"They may be in a cutscene. Message them, or keep this page open: you get in when they answer.", "房主可能正在过场中。给房主发消息，或保持此页打开：房主回应后你就会进入。"},
    {"The host's game has not answered yet.", "房主的游戏还没有回应。"},
    {"Ask the host to choose Host (Multiplayer tab, or the title screen). Keep this page open: it joins by itself.", "请房主选择「创建房间」（「联机」页或标题画面）。保持此页打开：会自动加入。"},
    {"Ask the host to choose Host (Multiplayer tab, or the title screen). If they host already, send them this answer code: {}", "请房主选“创建房间”（联机页或标题）。已建的话，把这个应答码发给他：{}"},
    {"Joining the host's game...", "正在加入房主的游戏…"},
    {"Looking for the host's game...", "正在寻找房主的游戏…"},
    {"Invite", "邀请"},
    
    {"Only the host has the code: ask for it.", "只有房主有邀请码：向他要。"},
    {"Host", "房主"},
    {"You stop hearing them. Only in your game: nobody is told.", "你不再听到他说话。只在你这边生效，不会通知任何人。"},
    {"Their chat lines stop showing in your game. Nobody is told.", "他的聊天不再显示在你的游戏里。不会通知任何人。"},
    {"Teleport to them", "传送到他身边"},
    {"Your Link goes to where they stand, as /teleport does (they must not be busy or in a boss fight).",
     "你的林克传送到他站的位置，效果同 /teleport（他不能正在忙碌或打 BOSS）。"},
    {"This is you. Pick another player to mute them or go to them.", "这是你自己。选择其他玩家可以屏蔽他或传送到他那里。"},
    {"The server stops passing their voice on to anyone.", "服务器不再把他的语音转发给任何人。"},
    {"The server drops their chat lines.", "服务器会丢弃他的聊天消息。"},
    {"Kick", "踢出"},
    {"Takes them out of the game. They can join again.", "把他踢出游戏，他还能再加入。"},
    {"Resync from host", "从房主重新同步"},
    {"Gets the host's save again. Back on the title, it is switched to once the chat says Success; while you play nothing changes until then. Your own saves are never touched.", "重新取房主的存档：回标题，聊天显示 Success 后载入即可；你的档不变。"},
    {"Asked the host for its save: the chat says how it goes.", "已向房主要存档：进展见聊天。"},
    {"downed", "倒地"},
    {"out", "出局"},
    {"fainted", "力尽"},
    {"talking", "说话中"},
    {"muted", "已静音"},
    {"voice", "语音"},
    {"chat", "聊天"},
    {"voice and chat", "语音和聊天"},
    {"Off / On", "关 / 开"},
    {"red", "红色"},
    {"orange", "橙色"},
    {"yellow", "黄色"},
    {"green", "绿色"},
    {"cyan", "青色"},
    {"blue", "蓝色"},
    {"purple", "紫色"},
    {"pink", "粉色"},
    {"white", "白色"},
    {"black", "黑色"},
    {"brown", "棕色"},
    {"gray", "灰色"},
    {"grey", "灰色"},
    {"This mod is gone from the folder.", "这个模组已从文件夹里消失。"},
    {"Randomizer", "随机模式"},
    {"Off: the game leaves this mod out from its next start.", "关闭：游戏下次启动时不会加载这个模组。"},
    {"(empty)", "（空）"},
    {"In this co-op game the host sets this.", "联机时由房主设置。"},
    {"Counts after a restart.", "重启后生效。"},
    {"Type or Ctrl+V, then Enter. Esc: as it was.", "输入或按 Ctrl+V，然后按 Enter。Esc：保持原样。"},
    {"{} characters ({} of {} bytes)", "{} 个字符（{} / {} 字节）"},
    {"Reset the game to use the changes.", "重启游戏以应用改动。"},
    {"Switch", "切换"},
    {"Co-op: waiting for the host's list of mods.", "联机：正在等待房主的模组列表。"},
    {"Co-op: your mods match the host's.", "联机：你的模组与房主一致。"},
    {"Host: {}", "房主：{}"},
    {"Host: {} (you)", "房主：{}（你）"},
    {"{} (you)", "{}（你）"},
    {"Players: {}", "玩家：{}"},
    {"Player {}", "玩家 {}"},
    {", the host", "，房主"},
    {"{} hearts", "{} 颗心"},
    {"{} ms", "{} 毫秒"},
    {"{} / {} hearts", "{} / {} 颗心"},
    {"{} more player can join", "还能进 {} 人"},
    {"{} more players can join", "还能进 {} 人"},
    {"The host muted their {} for everyone.", "房主对所有人屏蔽了他的{}。"},
    {"Teleporting to {}: the chat says how it goes.", "正在传送到 {}：过程会显示在聊天里。"},
    {"Kicking {}.", "正在踢出 {}。"},
    {"Banning {}.", "正在封禁 {}。"},
    {"Restart needed: {}", "需要重启：{}"},
    {"No mods in {}. Put each mod in its own folder there.", "{} 里没有模组。每个模组放一个自己的文件夹。"},
    {"Randomizer: {}", "随机模式：{}"},
    {"Co-op: {}", "联机：{}"},
    {"Player {} (you)", "玩家 {}（你）"},
    {"Player {}. Press to see what you can do.", "玩家 {}。按这里查看能做些什么。"},
    {"Player {}. Press to see yourself.", "玩家 {}。按这里查看自己的情况。"},
    {"Voice mode", "语音模式"},
    {"Open mic: heard when you speak. Push to talk: only while you hold {}. Best on speakers.",
     "自由麦：说话即被听到（静音和轻声不发送）。按键说话：按住 {} 才发送；用音箱时建议开。"},
    {"When a friend's game shows an answer code: copy the code they send, then press this.",
     "仅当朋友的游戏显示「应答码」（他被路由器挡住）时：复制他发来的码，再按这里。"},
    {"Your friend's router blocks the way in: send them this answer code (it is copied already); they paste it on their Host page.",
     "朋友的游戏被路由器挡住了：把这个应答码发给他（已复制），他粘贴到自己的「创建房间」页。"},
    {"Joins the last game you were in, with the same code. It works while your friend is still hosting that game.",
     "用同一邀请码回到上次的房间（朋友仍在开房时有效）。"},
    {"The colour of your Link's tunic and cap. By player number: each their own.",
     "你的林克束衣和帽子的颜色，你自己和其他玩家看到的样子。按玩家编号：每人用自己的颜色。"},
    {"Talk with players near your Link; farther away is quieter. Off: no voices at all.",
     "用麦克风与林克附近的玩家说话；离得越远声音越小。关闭：不发送也不接收语音。"},
    {"Push to talk", "按键说话"},
    // (the start screen's ask for a /bugreport after a crash, coop_problem_ask.h kWords: 40 bytes each at most)
    {"The game crashed last time.", "游戏上次崩溃了。"},
    {"Loading got stuck last time.", "上次载入卡住了。"},
    {"Please send /bugreport on Discord", "请在 Discord 发送 /bugreport"},
    {"with the zip of collect-logs.cmd.", "附上 collect-logs.cmd 的压缩包。"},
    {"OK", "确定"},
    // (a character not downloaded, Snail's Character Select: coop_char_slots.h MissingLine)
    {"This character is not downloaded: press N at the kit's start to get Snail's NPC characters.", "这个角色还没下载：在套件启动时按 N，即可获取 Snail 的 NPC 角色。"},
    {"A player", "一名玩家"},
    {"{} plays a character you have not downloaded, shown as Link (press N at the kit's start to get Snail's NPC characters).", "{} 用的角色你还没下载，显示为林克（在套件启动时按 N，即可获取 Snail 的 NPC 角色）。"},
    {"Player {} plays a character you have not downloaded, shown as Link (press N at the kit's start to get Snail's NPC characters).", "玩家 {} 用的角色你还没下载，显示为林克（在套件启动时按 N，即可获取 Snail 的 NPC 角色）。"},
    {"Open mic", "自由麦"},
    {"The host only: takes that player out of the game. They can join again.", "仅房主：把该玩家踢出游戏。他还能再加入。"},
    {"Undoes /mute (add voice or chat for only that).", "撤销 /mute（只对语音或聊天就加 voice 或 chat）。"},
    
    
    {"VPN", "VPN"},
    {"Your friend's router blocks the way in: send them this answer code (it is copied already); they paste it on their Host page.",
     "朋友的游戏被路由器挡住了：把这个应答码发给他（已复制），他粘贴到自己的「创建房间」页。"},
    
    {"Elite", "精英"},
    {"You", "你"},
    {"You are down", "你倒下了"},
    {"is reviving you", "正在救你"},
    {"Reviving", "正在救"},
    {"Hold B to revive", "按住 B 施救"},
    {"Watching", "正在观看"},
    {"You gave up", "你放弃了"},
    {"Time ran out", "时间到了"},
    {"The fight is on", "头目战仍在继续"},
    {"back when no enemy is near", "附近没有敌人时回来"},
    {"back when the boss falls", "头目倒下后回来"},
    {"back at the next wave", "下一波开始时回来"},
    {"no respawns left", "没有剩余的复活次数"},
    {"A: next player", "A：下一位玩家"},
    {"(out of sight)", "（不在视野内）"},
    {"all", "全部"},
    {"none (keyboard + mouse)", "不读（键盘和鼠标）"},
    {" (not connected)", "（未连接）"},
    {"window in front", "窗口在前台"},
    {"also in background", "后台也有效"},
    {"off", "关闭"},
    {"Tunic", "束衣"},
    {"Kokiri Tunic", "科奇里束衣"},
    {"Goron Tunic", "哥隆束衣"},
    {"Zora Tunic", "佐拉束衣"},
    {"Hylian Shield", "海利亚盾"},
    {"Mirror Shield", "镜盾"},
    {"Deku Shield", "德库盾"},
    {"Kokiri Sword", "科奇里剑"},
    {"Master Sword", "大师之剑"},
    {"Biggoron's Sword", "大古隆之剑"},
    {"Boots", "靴子"},
    {"Gauntlets", "护手"},
    {"Frame", "外框"},
    {"Face", "面"},
    {"Emblem", "纹章"},
    {"Rim", "边"},
    {"Mirror", "镜面"},
    {"Wood", "木"},
    {"Blade", "剑身"},
    {"Hilt", "剑柄"},
    {"Leather", "皮革"},
    {"Metal", "金属"},
    {"The tunic and the cap (one piece on adult Link).", "束衣和帽子（成年林克是连体的）。"},
    {"The red cloth; the gold trim and the plates stay.", "红色布料；金色滚边和甲片不变。"},
    {"The blue cloth and the scale pattern.", "蓝色布料和鳞片花纹。"},
    {"The metal rim, and the cross on the back.", "金属外框，以及背面的十字。"},
    {"The blue face.", "蓝色的盾面。"},
    {"The red bird; the gold Triforce stays.", "红色鸟纹；金色三角不变。"},
    {"The red rim.", "红色边。"},
    {"The mirror.", "镜面。"},
    {"The whole shield: it is one piece of wood.", "整个盾：它是一整块木头。"},
    {"The blade only: the grip is the Hilt below.", "仅剑身：握柄是下面的剑柄。"},
    {"The blade only: the grip and wings are the Hilt below; the gold stays.", "仅剑身：握柄和翼是下面的剑柄；金色部分不变。"},
    {"The leather grip.", "皮革握柄。"},
    {"The blue grip and wings; the gold and the gem stay.", "蓝色握柄和翼；金色部分与宝石不变。"},
    {"The blue grip.", "蓝色握柄。"},
    {"The leather of every pair: the Kokiri, Hover and Iron Boots (young Link's belts too).",
     "每一双的皮革：科奇里靴、浮空靴和铁靴（幼年林克的腰带也是）。"},
    {"The metal of the Silver and the Golden Gauntlets.", "银色护手和金色护手的金属部分。"},
    {"Cap trim", "帽子饰边"},
    {"Same as tunic", "同束衣"},
    {"All parts as in the game", "全部恢复游戏自带"},
    {"Default colour", "游戏自带的颜色"},
    {"This part back to the game's own colour.", "把这个部位恢复成游戏自带的颜色。"},
    {"Back to the list of parts.", "回到部位列表。"},
    {"Preset", "预设"},
    {"Left and Right: the preset colours.", "左右：预设颜色。"},
    {"Mixed", "自定义"},
    {"Colour", "颜色"},
    {"Mix", "调色"},
    {"Red", "红"},
    {"Green", "绿"},
    {"Blue", "蓝"},
    
    {"OoT Remake Randomizer", "OoT Remake 随机模式"},
    {"Seed", "种子"},
    {"Game folder", "游戏文件夹"},
    {"OOTRR program", "OOTRR 程序"},
    {"On: the game plays a randomized seed (start a new save for it).", "开启：游戏按随机种子运行（需要开一个新存档）。"},
    {"Letters and digits. Empty: a new one is made. In co-op the host's seed is everyone's.",
     "字母和数字。留空：自动生成。联机时所有人用房主的种子。"},
    
    {"Only for other game files (1.1.1, with Pack, Banc, Event and System). Empty: the kit's own (romfs beside the game).",
     "只在用别的游戏文件时填（1.1.1，含 Pack、Banc、Event、System）。留空用套件自带的。"},
    {"Only for another OOTRR. Empty: the one the kit brings (tools\\ootrr beside the game).",
     "只在用别的 OOTRR 时填。留空：用工具包自带的（游戏旁边的 tools\\ootrr）。"},
    {"Shuffles chests, dungeon items and rewards (OOTRR). In co-op everyone plays the host's seed and every pickup is shared. A new seed needs a restart of the game, never a game build.",
     "打乱宝箱、迷宫道具和奖励（OOTRR）。联机共用房主的种子，拾取共享；换种子重启即可。"},
    
    {"Enemy forms", "敌人形态"},
    {"the co-op mod", "联机模组"},
    {"Its own On setting is its switch.", "请用它自己的开关。"},
    {"Experimental. Play as the enemies you beat: hold the left stick in (keyboard: Ctrl) to pick one. Off by default. In co-op the host's switch is everyone's.",
     "实验性。扮演你打败过的敌人：按住左摇杆（键盘：Ctrl）选一个。默认关闭。联机时以房主的开关为准。"},
    {"Experimental. On: hold the left stick in to turn into an enemy you have beaten. In co-op the host's switch is everyone's.",
     "实验性。开启：按住左摇杆变成你打败过的敌人。联机时以房主的开关为准。"},
    {"By {}", "作者：{}"},
    {", version {}", "，版本 {}"},
    {"The order of the mods changed: it counts from the next start.", "模组顺序已改变：下次启动生效。"},
    {"changes at the next start.", "将在下次启动生效。"},
    
    {"below", "下层"},
    {"above", "上层"},
    {"By", "作者"},
    {", version", "，版本"},
    {"Push to talk: only while you hold", "按键说话：只有按住"},
    {"Best on speakers.", "用音箱时建议开，可防回声。"},
    {". Press to see ", "。按这里查看"},
    {"yourself.", "自己的情况。"},
    {"what you can do.", "能做些什么。"},
    {"Open mic: heard when you speak.", "自由麦：说话即被听到。"},
    {", ", "，"},
    {"Host: ", "房主："},
    {"Default", "默认"},
    {"Easy", "简单"},
    {"Open world", "开放世界"},
    {"Keysanity", "钥匙乱序"},
    {"Full shuffle", "完全乱序"},

    {"IP address", "IP 地址"},
    {"Port", "端口"},
    {"Port when you host", "建房端口"},
    {"The UDP port others reach you on (1 to 65535). A change restarts hosting.",
     "其他玩家连你的 UDP 端口（默认 27510），1 到 65535。建房中改动会重建房间。"},
    {"The host's UDP port (default 27510). Type a number from 1 to 65535.",
     "房主的 UDP 端口（默认 27510）。输入 1 到 65535 之间的数字。"},
    {"The UDP port your game listens on when you host: 1 to 65535 (default 27510).",
     "你建房时游戏监听的 UDP 端口（默认 27510）。输入 1 到 65535 之间的数字。"},
    {"IP address: enter a valid IP address or host name (with optional :port). It was not changed.",
     "IP 地址：请输入有效的 IP 地址或主机名（可带 :端口），未修改。"},
    {"Port: enter a number from 1 to 65535. It was not changed.",
     "端口：请输入 1 到 65535 之间的数字，未修改。"},
    {"Password", "密码"},
    {"Password: no spaces, at most 128 characters. It was not changed.",
     "密码：不能有空格，最多 128 个字符，未修改。"},
    // The boss room's chat notices (lichii/hook/coop_boss.cpp, #50): "<name> took the blue warp".
    {"{} took the blue warp", "{} 进入了蓝色传送光"},
    {"{} left the boss room", "{} 离开了 Boss 房间"},
    // ---- Ours, on top of the co-op release before this one (the tabs, the chat's notices, the
    //      pickup notices, the item and place names) ----
    {"connection lost, reconnecting", "连接断了，正在重连"},
    {"connection too slow for the game's traffic, reconnecting", "连接太慢，跟不上游戏的数据，正在重连"},
    {"the host muted your chat: nobody sees it", "房主屏蔽了你的聊天：现在没人看得到"},
    {"you host now: the Lobby's host controls are yours", "你现在是房主：「大厅」页的房主操作归你了"},
    {"Difficulty: could not be sent", "难度：没能发出去"},
    {"teleport: wait until your game is loaded", "传送：等你的游戏载入好"},
    {"teleport: not during a cutscene or a talk", "传送：过场或对话时不行"},
    {"teleport: not during your boss fight", "传送：打 Boss 的时候不行"},
    {"teleport: stopped: your game got busy (a load, a cutscene or a fight)", "传送：已停下：你的游戏忙起来了（载入、过场或战斗）"},
    {"teleport: talk to someone or read a sign within a minute to go there", "传送：一分钟内和某人说话或读一个告示，就能过去"},
    {"teleport: the game did not change scene in time; stopped", "传送：游戏没能及时换场景，已停下"},
    {"teleport: stopped: the new scene did not settle", "传送：已停下：新场景没稳定下来"},
    {"teleport: off in this game (LICHII_COOP_TELEPORT=0)", "传送：本局关掉了（LICHII_COOP_TELEPORT=0）"},
    {"teleport: could not ask (not connected?)", "传送：问不到对方（没连上？）"},
    {"teleport: stopped: the connection was lost", "传送：已停下：连接断了"},
    {"lobby: not connected", "大厅：没连上"},
    {"lobby: could not be sent", "大厅：没能发出去"},
    {"Mods: yours now match the host's", "模组：你的和房主一致了"},
    {"child", "少年"},
    {"adult", "成年"},
    {"Normal", "普通"},
    {"Hard", "困难"},
    {"Custom", "自定义"},
    {" (not scaled)", "（不随人数）"},
    {"joined as player {}", "已加入：玩家 {}"},
    {"reconnected as player {}", "已重新连上：玩家 {}"},
    {"{} joined", "{} 加入了"},
    {"{} left", "{} 离开了"},
    {"that name is in use here or not allowed: you are still {}", "这个名字这里有人在用，或者不允许：你还叫 {}"},
    {"you are now called {}", "你现在叫 {}"},
    {"{} is now called {}", "{} 现在叫 {}"},
    {"server {}", "服务器：{}"},
    {"and {} more", "还有 {} 个"},
    {"teleport: next to {}", "传送：已经到 {} 身边"},
    {"teleport: asking {} where they are", "传送：在问 {} 在哪里"},
    {"teleport: {} is coming to you", "传送：{} 正在过来"},
    {"teleport: stopped: you left {}", "传送：已停下：你离开了 {}"},
    {"teleport: stopped: {} left", "传送：已停下：{} 离开了"},
    {"Difficulty: {} ({} players): life {}%, damage {}%, enemies {}%; bosses: life {}%, damage {}%", "难度 {}（{}人）生命{}% 伤害{}% 敌人{}% · Boss生命{}% 伤害{}%"},
    {"Difficulty: {} ({} player): life {}%, damage {}%, enemies {}%; bosses: life {}%, damage {}%", "难度 {}（{}人）生命{}% 伤害{}% 敌人{}% · Boss生命{}% 伤害{}%"},
    {"Enemy life {}%, damage {}%, number {}%. Boss life {}%, damage {}%.", "敌人生命{}%，伤害{}%，数量{}%。Boss生命{}%，伤害{}%。"},
    {"Difficulty: {}, {} players: life {}%, damage {}%, enemies {}%", "难度 {}（{}人）生命{}% 伤害{}% 敌人{}%"},
    {"Difficulty: {}, {} player: life {}%, damage {}%, enemies {}%", "难度 {}（{}人）生命{}% 伤害{}% 敌人{}%"},
    {"Bosses: life {}%, damage {}%", "Boss：生命{}% 伤害{}%"},
    {"Difficulty: {}: life {}%, damage {}%, enemies {}%", "难度 {}：生命{}% 伤害{}% 敌人{}%"},
    {"teleport: going to {} in {}", "传送：去 {} 所在的 {}"},
    {"teleport: {} has gone on to {}; you are where they were. Type /teleport again to follow", "传送：{} 已经去了 {}；你到了他刚才的位置。再输一次 /teleport 就能跟过去"},
    {"teleport: {} is in {}, a place for {} Link; yours is {}", "传送：{} 在 {}，那是{}林克去的地方；你这边是{}"},
    {"teleport: {} is in {} now: not moved there", "传送：{} 现在在 {}：没有过去"},
    {"teleport: {} is {} Link and you are {}: no teleport to another age's Link", "传送：{} 是{}林克，你是{}：不能传送到另一个时代的林克那里"},
    {"teleport: {} is busy now; you are where they were", "传送：{} 现在正忙；你到了他刚才的位置"},
    {"teleport: no answer from {}; you are where they were", "传送：{} 没回应；你到了他刚才的位置"},
    {"teleport: no answer from {} (an older build, or their game is busy)", "传送：{} 没回应（他的版本较旧，或者游戏正忙）"},
    {"teleport: {} is in a dungeon: you may need its items to get on from there", "传送：{} 在迷宫里：要从那里继续，可能需要里面的道具"},
    {"teleport: {} is in {}, a place /teleport cannot load (no start point known there)", "传送：{} 在 {}，那个地方 /teleport 载入不了（不知道起点）"},
    {"{}: not connected", "{}：没连上"},
    {"{}: only the host can do that", "{}：只有房主能做"},
    {"Only the host can start Heroes vs Villains.", "只有房主能开始英雄对反派。"},
    {"Only the host can stop Heroes vs Villains.", "只有房主能停止英雄对反派。"},
    {"Only the host starts it.", "只有房主能开始。"},
    {"Only the host starts it. {}", "只有房主能开始。{}"},
    {"Hunt", "猎杀"},
    {"All players ready", "所有玩家已就绪"},
    {"Alone", "只有你"},
    {"And more", "还有更多"},
    {"Checking every player...", "正在检查所有玩家…"},
    {"Copies the \"hv setup:\" line every log got on Start: paste it with a report.", "复制开始时写进每份日志的设置行：报告问题时贴上。"},
    {"Copies the setup as one \"hv setup:\" line (ready to start): paste it with a report.", "把当前设置复制成一行（等待开始）：报告问题时贴上。"},
    {"Each player picks their own side.", "每名玩家自己选阵营。"},
    {"Every check passed: Start is open.", "检查全部通过：可以开始了。"},
    {"Fix the lines above first.", "请先解决上面各项。"},
    {"Host assigns", "房主分配"},
    {"Not ready", "未就绪"},
    {"Once you host, every player's pack, mods and co-op release are checked here.", "开房后，这里会检查每名玩家的角色包、模组和联机版本。"},
    {"Players join once you host; each starts a Hero.", "开房后玩家才能加入；每人起初都是英雄。"},
    {"Players pick: each player picks Hero or Villain. Host assigns: the host sets every side on the rows below, past the Villains number too.", "玩家自选：各人选英雄或反派。房主分配：房主在下面各行设定每个人的阵营，可超过反派人数。"},
    {"Ready", "就绪"},
    {"Ready.", "就绪。"},
    {"Running", "进行中"},
    {"Running: Stop it first to turn it off.", "进行中：要关闭请先停止。"},
    {"Running: a new place counts at the next Start.", "进行中：新地点在下次开始时生效。"},
    {"Sides: Host assigns. The host picks the sides.", "阵营：房主分配。由房主决定阵营。"},
    {"Start hosting first: then the players join and Start puts it in force.", "请先开房：玩家加入后，按开始即可生效。"},
    {"Starts Heroes vs Villains for everyone.", "为所有人开始英雄对反派。"},
    {"Stops Heroes vs Villains for everyone: back to Ready to start, the sides kept.", "为所有人停止英雄对反派：回到等待开始，阵营保留。"},
    {"The host started it; only the host stops it.", "房主已开始；只有房主能停止。"},
    {"The server checks every player.", "服务器正在检查每名玩家。"},
    {"This player's side: Left, Right or A switches it.", "这名玩家的阵营：左右键或 A 切换。"},
    {"Villain", "反派"},
    {"Your side. Hero: you play Link. Villain: a spirit no enemy sees, who takes over an enemy by running into it (as /side villain). The host sets how many may be Villains.", "你的阵营。英雄：扮演林克。反派（/side villain）：敌人看不见的幽魂，撞上即可附身。人数由房主定。"},
    {"Test alone", "单人测试"},
    {"Starts it with nobody else, to try it (the chat says \"hv setup: test alone\").", "没有别人也开始，用来试玩（聊天栏会提示）。"},
    {"Match", "比赛"},
    {"Needs at least one Hero and one Villain", "至少需要一名英雄和一名反派"},
    {"Nobody to play against", "没有对手"},
    {"Race mode is on: turn it off first", "竞速模式开着：请先关掉"},
    {"The place is not one this kit knows", "这个版本不认识这个地点"},
    {"Your co-op release differs: run Update", "你的联机版本不同：请运行更新"},
    {"Your co-op release differs: run Update.", "你的联机版本不同：请运行更新。"},
    {"Your game is still checking its pack", "你的游戏还在检查角色包"},
    {"Your game is still checking its pack.", "你的游戏还在检查角色包。"},
    {"Your game is still reading its mods", "你的游戏还在读取模组"},
    {"Your game is still reading its mods.", "你的游戏还在读取模组。"},
    {"Your mods differ: open the Mods tab", "你的模组不同：请打开「模组」页"},
    {"Your mods differ: open the Mods tab.", "你的模组不同：请打开「模组」页。"},
    {"Your puppet pack is older: run Update", "你的角色包较旧：请运行更新"},
    {"Your puppet pack is older: run Update.", "你的角色包较旧：请运行更新。"},
    {"Your randomizer seed is not the host's", "你的随机种子和房主的不一样"},
    {"Your randomizer seed is not the host's.", "你的随机种子和房主的不一样。"},
    {"Pack older", "角色包较旧"},
    {"Reading mods", "读取模组中"},
    {"Mods differ", "模组不同"},
    {"Other seed", "种子不同"},
    {"Other release", "版本不同"},
    {"{}: another co-op release", "{}：联机版本不同"},
    {"{}: checking...", "{}：检查中…"},
    {"{}: mods differ from yours (Mods tab says which)", "{}：模组和你的不同（「模组」页会列出）"},
    {"{}: mods not read yet", "{}：模组还没读完"},
    {"{}: plays another randomizer seed", "{}：用的是另一个随机种子"},
    {"{}: puppet pack is older (enemies missing)", "{}：角色包较旧（缺少敌人）"},
    {"{}: puppet pack is older (no spirit)", "{}：角色包较旧（没有幽魂）"},
    {"Cancel join", "取消加入"},
    {"Stays in your game: nothing is joined.", "留在自己的游戏里，不加入任何房间。"},
    {"Join without saving", "不存档直接加入"},
    {"Joins now. What you did since your last save is lost.", "现在就加入。上次存档之后的进度会丢失。"},
    {"Pastes the code, saves your game, joins, then loads your friend's save at the title.", "粘贴邀请码并存档，加入后在标题画面载入朋友的存档。"},
    {"Saves your game, joins, then loads your friend's save from the title screen.", "先存档再加入，然后从标题画面载入朋友的存档。"},
    {"Saves your game, joins your last co-op game, then loads your friend's save at the title.", "先存档，加入上次的联机房间，再在标题画面载入朋友的存档。"},
    {"Every value: lives, respawns, rounds, ambush protection, Malice, names.", "全部数值：命数、重生、回合、防伏击保护、恶意值、名字。"},
    {"Load your save first: the Place is checked against it.", "请先载入存档：要按它来检查地点。"},
    {"{} is not yet entered on this save: pick another Place.", "这个存档还没进过{}：请另选地点。"},
    {"Sets the values at once. Casual: the usual. Hunt: tougher Villains. Match: rounds.", "一次设好所有数值。休闲：常规。猎杀：反派更强。比赛：分回合。"},
    {"Whole world: everyone plays where they are. A dungeon: on Start everyone goes to its entrance, any age. Only dungeons this save has entered.", "整个世界：各人在原地游玩。迷宫：开始时所有人到它的入口，年龄不限。只列出这个存档进过的迷宫。"},
    {"{}: could not be sent", "{}：没能发出去"},
    {"refused: {}", "被拒绝：{}"},
    {"Mods: yours differ from the host's ({}): see the Mods tab", "模组：你的和房主不一样（{}）：看「模组」页"},
    {"Mods: player {} ({}) has {} mods unlike yours", "模组：玩家 {}（{}）有 {} 个模组和你不一样"},
    {"Mods: player {} has {} mods unlike yours", "模组：玩家 {} 有 {} 个模组和你不一样"},
    {"Mods: player {} has {} mod unlike yours", "模组：玩家 {} 有 {} 个模组和你不一样"},
    {"Mods: player {} ({}) has {} mod unlike yours", "模组：玩家 {}（{}）有 {} 个模组和你不一样"},
    {"{} got the {} - you got one too!", "{} 拿到了{} —— 你也得到了一个！"},
    {"{} got the {} - you got them too!", "{} 拿到了{} —— 你也得到了！"},
    {"{} got the {}", "{} 拿到了{}"},
    {"{} found a Small Key ({}) - the group has {}", "{} 找到一把小钥匙（{}）—— 队伍现在有 {} 把"},
    {"{} got the map ({})", "{} 拿到了地图（{}）"},
    {"{} got the compass ({})", "{} 拿到了指南针（{}）"},
    {"{} got the Boss Key ({})", "{} 拿到了 Boss 钥匙（{}）"},
    {"{} got a Heart Container - your max health went up", "{} 得到一颗心之容器 —— 最大生命值提升了"},
    {"{} got a Heart Container", "{} 得到一颗心之容器"},
    {"{} got a Gold Skulltula token ({})", "{} 得到一枚金色骷髅蜘蛛徽章（{}）"},
    {"{} learned {}", "{} 学会了{}"},
    {"Synced with the group: {}", "已与队伍同步：{}"},
    {"{} loaded a save - the group follows it ({} changed)", "{} 载入了存档 —— 队伍跟着切换（{} 项变化）"},
    {"...and {} more from the group", "……还有 {} 条队伍的消息"},
    {"items", "道具"},
    {"songs", "歌曲"},
    {"keys", "钥匙"},
    {"maps and compasses", "地图和指南针"},
    {"heart containers", "心之容器"},
    {"tokens", "徽章"},
    {"other things", "其他东西"},
    {"Someone", "某人"},
    {"Pocket Cucco", "口袋咕咕鸡"},
    {"Pocket Egg", "口袋蛋"},
    {"Bomb Bag Small", "小炸弹袋"},
    {"Bomb Bag Medium", "中炸弹袋"},
    {"Bomb Bag Large", "大炸弹袋"},
    {"Bombchus", "炸弹鼠"},
    {"Piece of Heart", "心之碎片"},
    {"Heart Container", "心之容器"},
    {"Small Key", "小钥匙"},
    {"Boss Key", "Boss 钥匙"},
    {"Longshot", "长钩索"},
    {"Boomerang", "回旋镖"},
    {"Lens of Truth", "真实之镜"},
    {"Magic Bean", "魔法豆"},
    {"Magic Bean Pack", "魔法豆袋"},
    {"Mask Keaton", "基顿面具"},
    {"Mask Skull", "骷髅面具"},
    {"Mask Spooky", "恐怖面具"},
    {"Mask Gerudo", "格鲁德面具"},
    {"Mask Truth", "真实面具"},
    {"Mask Zora", "佐拉面具"},
    {"Mask Goron", "哥隆面具"},
    {"Mask Bunny", "兔子头巾"},
    {"Weird Egg", "奇怪的蛋"},
    {"Chicken", "咕咕鸡"},
    {"Zelda Letter", "塞尔达的信"},
    {"Weird Bottle", "奇怪的瓶子"},
    {"Empty Bottle", "空瓶"},
    {"Red Potion", "红药水"},
    {"Green Potion", "绿药水"},
    {"Blue Potion", "蓝药水"},
    {"Fairy", "妖精"},
    {"Fish", "鱼"},
    {"Milk", "牛奶"},
    {"Rutos Letter", "露多公主的信"},
    {"Poacher's Saw", "盗猎者的锯"},
    {"Broken Goron's Sword", "折断的大哥隆之剑"},
    {"Prescription", "处方"},
    {"Eyeball Frog", "眼球蛙"},
    {"Eyedrops", "眼药水"},
    {"Claim Check", "取货单"},
    {"Ocarina", "陶笛"},
    {"Stick", "木棒"},
    {"Nut", "坚果"},
    {"Bean", "豆子"},
    {"Hammer", "锤子"},
    {"Slingshot", "弹弓"},
    {"Bow", "弓"},
    {"Arrow", "箭"},
    {"Scale", "鳞"},
    {"Gauntlet", "护手"},
    {"Shield", "盾"},
    {"Sword", "剑"},
    {"Stone", "宝石"},
    {"Medal", "徽章"},
    {"Fire", "火"},
    {"Ice", "冰"},
    {"Light", "光"},
    {"Forest", "森"},
    {"Water", "水"},
    {"Shadow", "暗"},
    {"Spirit", "魂"},
    {"Fairy Slingshot", "妖精弹弓"},
    {"Fairy Bow", "妖精弓"},
    {"Fire Arrows", "火箭"},
    {"Ice Arrows", "冰箭"},
    {"Light Arrows", "光箭"},
    {"Fairy Ocarina", "妖精陶笛"},
    {"Ocarina of Time", "时之陶笛"},
    {"Bombs", "炸弹"},
    {"Deku Nuts", "德库坚果"},
    {"Deku Seeds", "德库种子"},
    {"Deku Sticks", "德库木棒"},
    {"Megaton Hammer", "巨力锤"},
    {"Nayru's Love", "娜露之爱"},
    {"Din's Fire", "汀之炎"},
    {"Farore's Wind", "法罗之风"},
    {"Silver Scale", "银鳞"},
    {"Golden Scale", "金鳞"},
    {"Kokiri's Emerald", "科吉里的翠玉"},
    {"Goron's Ruby", "哥隆的红玉"},
    {"Zora's Sapphire", "佐拉的蓝玉"},
    {"Forest Medallion", "森之徽章"},
    {"Fire Medallion", "火之徽章"},
    {"Water Medallion", "水之徽章"},
    {"Shadow Medallion", "暗之徽章"},
    {"Spirit Medallion", "魂之徽章"},
    {"Light Medallion", "光之徽章"},
    {"Gerudo Membership Card", "格鲁德会员卡"},
    {"Giant's Knife", "巨人的小刀"},
    {"Hover Boots", "浮空靴"},
    {"Iron Boots", "铁靴"},
    {"Silver Gauntlets", "银护手"},
    {"Golden Gauntlets", "金护手"},
    {"Zelda's Lullaby", "塞尔达的摇篮曲"},
    {"Epona's Song", "艾波娜之歌"},
    {"Saria's Song", "萨莉亚之歌"},
    {"Sun's Song", "太阳之歌"},
    {"Song of Time", "时之歌"},
    {"Scarecrow's Song", "稻草人之歌"},
    {"Minuet of Forest", "森之小步舞曲"},
    {"Bolero of Fire", "火之波丽露"},
    {"Serenade of Water", "水之小夜曲"},
    {"Nocturne of Shadow", "暗之夜曲"},
    {"Requiem of Spirit", "魂之安魂曲"},
    {"Prelude of Light", "光之前奏曲"},
    {"Deku Tree", "德库大树"},
    {"Dodongo's Cavern", "多多哥洞窟"},
    {"Jabu-Jabu's Belly", "加布加布大人腹中"},
    {"Ganon's Castle", "加农城堡"},
    {"got the {} - you got one too!", "拿到了{} —— 你也得到了一个！"},
    {"got the {} - you got them too!", "拿到了{} —— 你也得到了！"},
    {"got the {}", "拿到了{}"},
    {"found a Small Key ({})", "找到一把小钥匙（{}）"},
    {"got the map ({})", "拿到了地图（{}）"},
    {"got the compass ({})", "拿到了指南针（{}）"},
    {"got the Boss Key ({})", "拿到了 Boss 钥匙（{}）"},
    {"got a Heart Container", "得到一颗心之容器"},
    {"got a Gold Skulltula token ({})", "得到一枚金色骷髅蜘蛛徽章（{}）"},
    {"learned {}", "学会了{}"},
    {", the ", "、"},
    {", ", "，"},
    {" - you got one too!", " —— 你也得到了一个！"},
    {" - you got them too!", " —— 你也得到了！"},
    {" - your max health went up", " —— 最大生命值提升了"},
    {" - the group has {}", "—— 队伍现在有 {} 把"},
    {"{} opened a chest", "{} 打开了一个宝箱"},
    {"{} got the heart container for everyone", "{} 拿到了心之容器，人人有份"},
    {"Goron's Bracelet", "哥隆手环"},
    {"Child's Clothes", "小孩的衣服"},
    {"Amiibo Mask", "Amiibo 面具"},
    {"Ruto's Letter", "露多公主的信"},
    {"Arrows", "箭"},
    {"Small Quiver", "小箭袋"},
    {"Medium Quiver", "中箭袋"},
    {"Large Quiver", "大箭袋"},
    {"Small Bullet Bag", "小弹丸袋"},
    {"Medium Bullet Bag", "中弹丸袋"},
    {"Large Bullet Bag", "大弹丸袋"},
    {"Small Nut Bag", "小坚果袋"},
    {"Medium Nut Bag", "中坚果袋"},
    {"Large Nut Bag", "大坚果袋"},
    {"Small Stick Bag", "小木棒袋"},
    {"Medium Stick Bag", "中木棒袋"},
    {"Large Stick Bag", "大木棒袋"},
    {"Child's Wallet", "小孩钱包"},
    {"Adult's Wallet", "大人钱包"},
    {"Giant's Wallet", "巨人钱包"},
    {"Stone of Agony", "痛苦之石"},
    {"Alarm Cucco", "报警咕咕鸡"},
    {"Cojiro", "可吉罗"},
    {"Odd Mushroom", "奇怪蘑菇"},
    {"Odd Potion", "奇怪药水"},
    {"Scrub's Business Seed", "德库商人的种子"},
    {"Kokiri Boots", "科吉里靴"},
    {"Magic Meter", "魔法槽"},
    {"Double Magic Meter", "双层魔法槽"},
    {"Double Defense", "双层防御"},
    {"Amiibo", "Amiibo"},
    {"Co-op Settings", "联机设置"},
    {"Options", "选项"},
    {"Colours", "颜色"},
    {"2 players", "2 人"},
    {"Solo", "单人"},
    {"Locked: beat Ganon", "未解锁：击败加农"},
    {"Beat Ganon to unlock it: then play again with the hearts you had and tougher enemies.", "击败加农后解锁：之后可以用当时的心数重玩，敌人也更强。"},
    {"Solo: your own saves. Multiplayer: separate saves for co-op. Switch on the title screen.", "单人：用你的存档。联机：独立的联机存档。在标题画面切换。"},
    {"Start a new file with this on: you keep your {} hearts, and enemies and bosses get 50% more life and 25% more damage for each level (up to NG+ {} now). In a game you host your level counts for everyone. Off: the game as it is.", "开启后新开档：保留 {} 颗心，每级敌人生命 +50%、伤害 +25%（最高 NG+ {}）。"},
    {"Press Leave, then join again.", "按「离开」，然后再加入一次。"},
    {"Press Leave.", "按「离开」。"},
    {"wrong join password", "加入密码不对"},
    {"this host asks for its join password on its own network too", "这个房主在自己的网络上也要加入密码"},
    {"wrong game build", "游戏版本不一致"},
    {"server full", "房间满了"},
    {"name taken", "名字被占了"},
    {"bad name", "名字不合法"},
    {"wrong protocol version", "协议版本不一致"},
    {"the host took you out of the game", "房主把你踢出了游戏"},
    {"the host banned you from this game", "房主在这个房间封禁了你"},
    {"The host took you out of the game.", "房主把你踢出了游戏。"},
    {"The host banned you from this game.", "房主在这个房间封禁了你。"},
    {"You can Join again.", "你可以重新加入。"},
    {"Session ended", "房间已结束"},
    // Every other refusal, what to do next, and the other ends of a session (coop/net/src/client.cpp, link_end.cpp).
    {"Update to the host's Squadala version, then Join again.",
     "更新到房主的 Squadala 版本，然后重新加入。"},
    {"In the older kit, start start-squadala.sh from a terminal and say yes to the update.",
     "在较旧的套件里，从终端运行 start-squadala.sh，并同意更新。"},
    {"Run Update.bat in the older kit.",
     "在较旧的套件里运行 Update.bat。"},
    {"Start Join.bat again with the new invite.",
     "用新的邀请重新启动 Join.bat。"},
    {"Start Join.bat again and type the right one.",
     "重新启动 Join.bat，输入正确的密码。"},
    {"The player with the older one: close the game, start Squadala again and say yes to the update.",
     "版本较旧的玩家：关闭游戏，重新启动 Squadala，并同意更新。"},
    {"The player with the older one: close the game, start start-squadala.sh from a terminal and say yes to the update.",
     "版本较旧的玩家：关闭游戏，在终端运行 start-squadala.sh，并同意更新。"},
    {"Both games need the same version of the game.",
     "双方的游戏版本必须相同。"},
    {"Join again when someone leaves.",
     "等有人离开后再加入。"},
    {"Pick another name in Multiplayer, Settings, You, then Join again.",
     "在「联机」的设置里换一个名字，然后重新加入。"},
    {"Type a name in Multiplayer, Settings, You, then Join again.",
     "在「联机」的设置里输入名字，然后重新加入。"},
    {"Type the password the host sent you in the Password row, then Join again.",
     "在密码一行输入房主发给你的密码，然后重新加入。"},
    {"Ask the host for the new invite, then Join with it.",
     "向房主要新的邀请，然后用它加入。"},
    {"Ask the host for it, type it in the Password row, then Join again.",
     "向房主要密码，在密码一行输入，然后重新加入。"},
    {"Ask the host, or try again later.",
     "问问房主，或稍后再试。"},
    {"Only games on the host's seed can join.",
     "只有使用房主种子的游戏才能加入。"},
    {"Your game switches its mods to match at the title. Then Join again.",
     "你的游戏会在标题画面切换模组来匹配。之后请重新加入。"},
    {"Match the host's mods (Mods tab), then Join again.",
     "让模组和房主一致（「模组」页），然后重新加入。"},
    {"Join again in a moment.",
     "稍等片刻再加入。"},
    {"Start the game again so it makes one, then Join again.",
     "重新启动游戏来生成密钥，然后重新加入。"},
    {"Ask the host to update, then Join again.",
     "请房主更新，之后你再重新加入。"},
    {"The host ended the session.",
     "房主结束了房间。"},
    {"the host ended the session", "房主结束了房间"},
    {"The host ended the session", "房主结束了房间"},
    {"The connection was lost and could not be made again. Co-op stopped: choose Join again to retry.",
     "连接断开，无法重新连上。联机已停止：选择重新加入再试一次。"},
    {"The connection keeps dropping ({}). Co-op stopped: choose Join again to retry.",
     "和房主的连接一直断开（{}）。联机已停止：选择重新加入再试一次。"},
    {"timeout",
     "超时"},
    {"closed by the host's server",
     "被房主的服务器关闭"},
    {"no answer to the join",
     "加入没有得到回应"},
    {"no route to the host",
     "无法连接到房主"},
    {"large packets lost",
     "较大的数据包丢失"},
    {"too slow",
     "太慢"},
    {"server could not send",
     "服务器无法发送"},
    {"the host did not let you in (they said no, did not answer in time, or left; the official game may let in only players who played there before, for a while)",
     "房主没有让你加入（拒绝了、没有及时回应或已离开；官方公开游戏可能暂时只让以前玩过的玩家加入）"},
    {"the host did not let you in (they said no, did not answer in time, or left; the official game may let in only players who played there before, for a while): ask them, or try again later",
     "房主没有让你加入（拒绝了、没有及时回应或已离开；官方公开游戏可能暂时只让以前玩过的玩家加入）：问问房主，或稍后再试"},
    {"The host did not let you in (they said no, did not answer in time, or left; the official game may let in only players who played there before, for a while): ask them, or try again later",
     "房主没有让你加入（拒绝了、没有及时回应或已离开；官方公开游戏可能暂时只让以前玩过的玩家加入）：问问房主，或稍后再试"},
    {"your mods differ from the host's, and a public game needs the same ones",
     "你的模组和房主不一样，公开房间需要相同的模组"},
    {"your mods differ from the host's, and a public game needs the same ones: the chat names them. Your game switches what it can at the title (the Mods tab shows the rest); then join again",
     "你的模组和房主不一样，公开房间需要相同的模组：聊天里会列出。你的游戏会在标题画面切换能切换的（其余见「模组」页）；之后请重新加入"},
    {"the host's game is still checking its randomizer seed",
     "房主的游戏还在检查随机种子"},
    {"the host's game is still checking its randomizer seed: join again in a moment",
     "房主的游戏还在检查随机种子：稍等片刻再加入"},
    {"public games need this game's player key (player-key.txt in the kit), and it sent none",
     "公开房间需要你的玩家密钥（套件里的 player-key.txt），但游戏没有发送"},
    {"public games need this game's player key (player-key.txt in the kit), and it sent none: start the game again so it makes one, then join again",
     "公开房间需要你的玩家密钥（套件里的 player-key.txt），但游戏没有发送：重新启动游戏来生成密钥，然后重新加入"},
    {"Older one: restart Squadala and say yes to the update.", "版本较旧的玩家：重启 Squadala 并同意更新。"},
    {"Older one: run start-squadala.sh and say yes to the update.", "版本较旧的玩家：运行 start-squadala.sh 并同意更新。"},
    {"the host did not let you in",
     "房主没有让你加入"},
    {"the host did not let you in: ask them, or try again later",
     "房主没有让你加入：问问房主，或稍后再试"},
    {"The host did not let you in: ask them, or try again later",
     "房主没有让你加入：问问房主，或稍后再试"},
    {"the host plays another randomizer seed than this game (or none)",
     "房主的随机种子和你的不同（或只有一方使用种子）"},
    {"the host plays another randomizer seed than this game (or none): only games on the host's seed join",
     "房主的随机种子和你的不同（或只有一方使用种子）：只有使用房主种子的游戏才能加入"},
    {"public games need this game's player key",
     "公开房间需要你的玩家密钥，但游戏没有发送"},
    {"public games need this game's player key: it sent none, start the game again so it makes one, then join again",
     "公开房间需要你的玩家密钥，但游戏没有发送：重新启动游戏来生成密钥，然后重新加入"},
    {"the server did not ask for the join password",
     "服务器没有要求加入密码"},
    {"the server did not ask for the join password: the host's server is older, or someone answered for it",
     "服务器没有要求加入密码：房主的服务器版本较旧，或有人冒充它应答"},
    {"another co-op version",
     "联机版本不同"},
    {"another co-op version: this game and the host's are different releases; run Update.bat in the older kit so both have the newest",
     "联机版本不同：你的游戏和房主的不是同一版本；在较旧的套件里运行 Update.bat，让双方都是最新版"},
    {"your enemy files differ from the host's",
     "你的敌人文件和房主不一样"},
    {"your enemy files differ from the host's: only games with the same enemy files join; both need the same Squadala version and the same enemy settings",
     "你的敌人文件和房主不一样：只有敌人文件相同的游戏才能加入；双方需要相同的 Squadala 版本和敌人设置"},
    {"wrong join password: ask the host for it, type it in the Password row and press Join again",
     "加入密码不对：向房主要密码，在密码一行输入，再按加入"},
    {"wrong join password: ask the host for it, then join again in the Multiplayer tab",
     "加入密码不对：向房主要密码，然后在「联机」页重新加入"},
    {"the host restarted its server (it has a new join password now)",
     "房主重启了服务器（现在有新的加入密码）"},
    {"the host restarted its server (it has a new join password now): ask the host for the new invite, then join with it in the Multiplayer tab",
     "房主重启了服务器（现在有新的加入密码）：向房主要新的邀请，然后在「联机」页用它加入"},
    {"the server did not ask for the join password, so the game did not join it unencrypted (every session has a password and is encrypted)",
     "服务器没有索取加入密码，所以游戏没有以未加密的方式连入（每个房间都有密码并且加密）"},
    {"wrong protocol version: this game and the server are different releases; the player with the older one: close the game, start Squadala again and say yes to the update",
     "协议版本不一致：你的游戏和服务器不是同一版本；版本较旧的玩家：关闭游戏，重新启动 Squadala，并同意更新"},
    {"wrong protocol version: this game and the server are different releases; the player with the older one: close the game, start start-squadala.sh from a terminal and say yes to the update",
     "协议版本不一致：你的游戏和服务器不是同一版本；版本较旧的玩家：关闭游戏，在终端运行 start-squadala.sh，并同意更新"},
    {"another co-op version: this game and the host's are different releases; the player with the older one: close the game, start Squadala again and say yes to the update",
     "联机版本不同：你的游戏和房主的不是同一版本；版本较旧的玩家：关闭游戏，重新启动 Squadala，并同意更新"},
    {"another co-op version: this game and the host's are different releases; the player with the older one: close the game, start start-squadala.sh from a terminal and say yes to the update",
     "联机版本不同：你的游戏和房主的不是同一版本；版本较旧的玩家：关闭游戏，在终端运行 start-squadala.sh，并同意更新"},
    // The refusal's full sentence (coop/net/src/client.cpp): the tab takes the part before ':'
    // (RefusedLine), and the chat writes the whole "refused: <reason>" line, so the sentence
    // itself has a line here too.
    {"wrong protocol version: this game and the server are different releases; run Update.bat in every kit, the host's too",
     "协议版本不一致：游戏和服务器不是同一版本；请在每份套件里都运行 Update.bat，房主的也要"},
    {"wrong join password: ask the host for it, then start Join.bat again and type it",
     "加入密码不对：向房主要密码，然后重新启动 Join.bat 输入"},
    {"this host asks for its join password on its own network too: type the password the host sent you, then join again",
     "这个房主在自己的网络上也要加入密码：输入房主发给你的密码，再加入一次"},
    {"The host took you out of the game: you can join again", "房主把你踢出了游戏：可以再加入"},
    {"The host banned you from this game", "房主在这个房间封禁了你"},
    {"You were kicked by a vote", "投票把你踢出了游戏"},
    {"You were kicked by a vote.", "投票把你踢出了游戏。"},
    {"You were kicked by an admin", "管理员把你踢出了游戏"},
    {"You were kicked by an admin.", "管理员把你踢出了游戏。"},
    {"You were banned by an admin", "管理员在这个房间封禁了你"},
    {"You were banned by an admin.", "管理员在这个房间封禁了你。"},
    {"A downed player waits for a revive: on or off, bleed-out time, revive hold and hearts.", "倒地的玩家等人救起（按住 B）：开关、等待时间、按住多久、恢复的红心。"},
    {"Let them in or refuse them on the Lobby's Let in page.", "在大厅的放行页同意或拒绝。"},
    {"the host took you out of the game: you can join again", "房主把你踢出了游戏：可以再加入"},
    {"the server did not ask for the join password, so the game did not join it unencrypted (every session has a password and is encrypted): the host's server is an older build, or someone on the way answered for it",
     "服务器没有索取加入密码，所以游戏没有以未加密的方式连入（每个房间都有密码并且加密）：房主的服务器是旧版本，或者途中有程序替它应答了"},
    {"the host restarted its server (it has a new join password now): ask the host for the new invite, then start Join.bat again with it",
     "房主重启了服务器（现在有新的加入密码）：向房主要新的邀请，然后重新用新密码启动 Join.bat"},
    {"unknown reason", "未知原因"},
    {"{} items", "{} 件道具"},
    {"{} songs", "{} 首歌曲"},
    {"{} keys", "{} 把钥匙"},
    {"{} maps and compasses", "{} 份地图和指南针"},
    {"{} heart containers", "{} 颗心之容器"},
    {"{} tokens", "{} 枚徽章"},
    {"{} other things", "{} 样其他东西"},
    {"Your friend's game turned this one away: {}", "朋友的房间拒绝了这次加入：{}。"},
    // (public games, 0.11.8)
    {"Game", "游戏"},
    {"Private game", "私人游戏"},
    {"Public game", "公开游戏"},
    {"Official public game", "官方公开游戏"},
    {"Public games", "公开游戏"},
    {"Page", "页"},
    {"This mod came without a description.", "这个模组没有附带说明。"},
    {"Turn the page", "翻页"},
    {"Left and Right (or A) turn the page of games.", "左右键（或A）翻到上一页或下一页的游戏。"},
    {"Public games ({})", "公开游戏（{}）"},
    {"Applies at your next Host: stop hosting, then start again.", "下次创建房间时生效：先停止，再重新创建。"},
    {"Your public game's name in Public games: 3 to 24 letters, digits, - or _. A ready one is offered; change it if you like.", "你的公开游戏的名字：3 到 24 个字母、数字、- 或 _，已给现成的一个，可改。"},
    {"Starts a public game on this PC: it shows in Public games, and anyone can join without a password.", "在这台电脑上开始公开游戏：它会显示在“公开游戏”中，任何人无需密码即可加入。"},
    {"No public games right now. Host one and choose Public game.", "现在没有公开游戏。创建一个，并选择“公开游戏”。"},
    {"Can't reach the game list. Check your internet connection, then press Refresh.", "无法连接游戏列表。请检查网络连接，然后按“刷新”。"},
    {"No network here. Check your internet connection, then press Refresh.", "这里没有网络。请检查网络连接，然后按“刷新”。"},
    {"The game list's server in Co-op Settings (Relay) is not right. Clear it to use the kit's own.", "联机设置中的游戏列表服务器（中转）不正确。清空它即可使用套件自带的。"},
    {"Needs the host's password", "需要房主的密码"},
    {"You need to update", "你需要更新"},
    {"The host needs to update", "房主需要更新"},
    {"Full", "已满"},
    {"Type the host's password on the Multiplayer tab.", "请在“多人游戏”页输入房主的密码。"},
    {"This game needs the host's password. Type it, then Join.", "这个游戏需要房主的密码。输入后按“加入”。"},
    {"Connecting...", "连接中…"},
    {"In a session", "已在房间中"},
    {"Copy answer code", "复制应答码"},
    {"Copy invite code", "复制邀请码"},
    {"Players (just you)", "玩家：只有你"},
    {"Leave (not in a session)", "离开（不在房间中）"},
    {"Not in a session", "不在房间中"},
    {"Started with the game", "联机随游戏启动"},
    {"Restart the game to change it", "重启游戏才能更改"},
    // menu-parity-0119: Co-op settings' host rows, and the pause tab's rows that had no line
    {"Approve joins", "入场审核"},
    {"Gold Skulltulas", "金色骷髅蜘蛛"},
    {"Shared", "共享"},
    {"Not shared", "不共享"},
    {"This game: Shared.", "本局：共享。"},
    {"This game: Not shared.", "本局：不共享。"},
    // The Gold Skulltulas row's help, joined (coop_pause_menu.cpp HostRuleLines).
    {"Applies at your next Host: stop hosting, then start again. This game: Shared.", "下次创建房间时生效：先停止，再重新创建。本局：共享。"},
    {"Yours, for the next game you host. This game: Shared.", "你下次开房时使用的设置。本局：共享。"},
    {"Applies at your next Host: stop hosting, then start again. This game: Not shared.", "下次创建房间时生效：先停止，再重新创建。本局：不共享。"},
    {"Yours, for the next game you host. This game: Not shared.", "你下次开房时使用的设置。本局：不共享。"},
    {"Shared: one token pickup counts for everyone. Applies at your next Host.", "共享：一人拾取徽章，所有人都计数。下次开房时生效。"},
    {"Not shared: everyone counts their own. Applies at your next Host.", "不共享：各人只计自己的。下次开房时生效。"},
    {"PvP", "玩家互伤"},
    {"Down but not out", "倒地复活"},
    {"Bleed-out time", "倒地时限"},
    {"Revive hold", "复活按住"},
    {"Revive hearts", "复活心数"},
    {"Yours, for the next game you host.", "你下次开房时使用的设置。"},
    {"On: whoever joins waits for your OK (Let in on Your game). Applies at your next Host.", "开启：申请加入的人要等你同意（“你的房间”里放行）。下次开房时生效。"},
    {"On: attacks hurt the other players too. Changes at once for everyone in your game.", "开启：攻击也会伤到其他玩家。在你的房间里立即对所有人生效。"},
    {"On: at no hearts a player goes down, no Game Over. Hold B beside them to revive them.", "开启：没心的玩家倒地爬行而非死亡，他人在旁按住 B 救起。对全房间生效。"},
    {"How long a downed player waits for a revive before the Game Over: 10 to 240 seconds.", "倒地的玩家等待救起的时间，过后游戏结束：10 到 240 秒。"},
    {"How long B is held beside a downed player to revive them (0.5 to 10 seconds, as /dbno hold).", "在倒地玩家旁边按住B复活所需的时间（0.5到10秒，同 /dbno hold）。"},
    {"Wait for the party", "等待队友"},
    {"On: at a boss door a banner says to wait for missing players. Nobody is stopped.", "开启：Boss 门的横幅会提示等待未到的玩家（不会阻拦任何人）。"},
    {"Says whether players are told to wait for the party in this game.", "显示这个房间是否提示玩家等待队友。"},
    {"The host only: tells players to wait for the party before a boss door, or stops it.", "仅房主：开启或关闭 Boss 门前等待队友的提示。"},
    {"The hearts a revived player gets back (0.5 to 20, as /dbno hearts).", "被复活的玩家恢复的心数（0.5到20，同 /dbno hearts）。"},
    {"Sent: the chat says what changed.", "已发送：聊天会说明改了什么。"},
    {"Password: ", "密码："},   // (the Join view's password field while typed, still empty)
    {"Join this game", "加入这个游戏"},
    {"This is you", "这是你"},
    {"Mute voice for all", "全房屏蔽语音"},
    {"Mute chat for all", "全房屏蔽聊天"},
    {"Paste answer code", "粘贴应答码"},
    {"Paste code and join", "粘贴邀请码并加入"},
    {"Copy network address", "复制同一网络那一行"},
    {"Host again", "重新开房"},
    {"Waiting for the host", "等待房主"},
    {"Room: {}", "房间：{}"},
    {"Copy room: {}", "复制房间：{}"},
    {"Players ({})", "玩家：{}"},
    {"Let in {}", "放行 {}"},
    {"Let in anyway", "仍放行"},
    {" on ", "，日期 "},
    {": the ban list matches them. Press to take it back.", "：封禁名单中有他。按此撤回。"},
    {"Banned", "已封禁"},
    {". Press to unban them.", "。按此解除封禁。"},
    {"Let in {} (+{})", "放行 {}（+{}）"},
    {"More players ({}/{})", "更多玩家（{}/{}）"},
    {"Local games ({})", "本机房间（{}）"},
    {"Online games ({})", "在线房间（{}）"},
    {"Next page ({}/{})", "下一页（{}/{}）"},
    {"Password: {}", "密码：{}"},
    {"Teleport to {}", "传送到 {}"},
    {"Kick {}", "踢出 {}"},
    {"A again: kick {}", "再按A：踢出 {}"},
    {"A again: ban {}", "再按A：封禁 {}"},
    {"Refuse {}", "拒绝 {}"},
    {"+{} more ask", "还有 {} 人申请"},
    {"+{} more asks", "还有 {} 人申请"},
    {"Letting in {}.", "已放行 {}。"},
    {"Refusing {}.", "已拒绝 {}。"},
    {"{} of {}", "{} / {}"},
    {"{} seconds", "{} 秒"},
    {"{} second", "{} 秒"},
    {"{} players", "{} 人"},
    {"{} ask to join", "{} 人申请加入"},
    {"{}  This network", "{}  本网络"},
    {"{}  Public", "{}  公开"},
    {"{}  Public, password", "{}  公开，需密码"},
    {"{}  Steam friend", "{}  Steam 好友"},
    {"Start a new file with this on: you keep your {} hearts, and enemies and bosses get 50% more life and 25% more damage for each level (up to NG+ {} now). Here the host's level counts, not yours. Off: the game as it is.", "开启后新开档：保留 {} 颗心，每级敌人生命 +50%、伤害 +25%（最高 NG+ {}）。这里按房主的等级计算，不按你的。关：原版游戏。"},
    {"Start a new file with this on: you keep your {} hearts, and enemies and bosses get 50% more life and 25% more damage for each level (up to NG+ {} now). This server has no host: your level does not count here. Off: the game as it is.", "开启后新开档：保留 {} 颗心，每级敌人生命 +50%、伤害 +25%（最高 NG+ {}）。这个服务器没有房主：你的等级在这里不算。关：原版游戏。"},
    {"Join {}", "加入 {}"},
    {"Joined {}", "已加入 {}"},
    {"With {}", "与 {}"},
    {"teleport: {} is busy (loading, a cutscene, a talk or in the air); try again soon", "传送：{} 正忙（读盘、过场、对话或空中）；稍后再试"},
    {"teleport: {} said no", "传送：{} 拒绝了"},
    {"teleport: {} is in a boss fight; no teleport there", "传送：{} 正在打 BOSS；那里不能传送"},
    {"teleport: {} is not in the game", "传送：{} 不在游戏里"},
    {"teleport: {} refused (reason {})", "传送：{} 拒绝了（原因 {}）"},
    // Unstuck and Come back where I left (coop_teleport.cpp, coop_teleport_game.cpp)
    {"Unstuck", "脱困"},
    {"To the nearest entrance here (in a boss fight: your boss room spot). Close the menu to go.", "去这里最近的入口（打 Boss 时：你在 Boss 房间的位置）。关上菜单就过去。"},
    {"Close the menu to use Unstuck", "关上菜单就会脱困"},
    {"Unstuck works once your game is loaded", "等你的游戏载入好才能脱困"},
    {"No Unstuck during a cutscene or a talk", "过场或对话时不能脱困"},
    {"No Unstuck during a round", "对局中不能脱困"},
    {"No Unstuck while you are being fought", "有人在和你打的时候不能脱困"},
    {"No Unstuck while you are down", "倒地时不能脱困"},
    {"No Unstuck while you are carried", "被人抬着时不能脱困"},
    {"Put the player down first, then use Unstuck", "先把那位玩家放下，再脱困"},
    {"Unstuck is ready again in {} s", "{} 秒后才能再次脱困"},
    {"Stand on the ground first, then use Unstuck", "先站到地面上，再脱困"},
    {"No Unstuck during your boss fight", "打 Boss 的时候不能脱困"},
    {"Unstuck knows no entrance for this place", "不知道这个地方的入口，无法脱困"},
    {"Unstuck does not work right now", "现在不能脱困"},
    {"Unstuck could not move you", "脱困没能移动你"},
    {"Unstuck stopped: the menu stayed open", "脱困已停下：菜单一直开着"},
    {"Unstuck stopped: your form did not end", "脱困已停下：你的变身没有结束"},
    {"You are back at your spot in the boss room", "你回到了 Boss 房间里你的位置"},
    {"You are back at the entrance: walk in through the boss door", "你回到了入口：从 Boss 门走进去"},
    {"You are back at the entrance", "你回到了入口"},
    {"You kept falling: back at your spot in the boss room", "你一直掉下去：已回到 Boss 房间里你的位置"},
    {"You kept falling: back at the entrance", "你一直掉下去：已回到入口"},
    {"You kept falling: now beside {}", "你一直掉下去：已到 {} 身边"},
    {"You are back where you left off", "你回到了上次离开的地方"},
    {"The host's save is coming: load a save once the chat says Success.", "房主的存档马上到：等聊天显示 Success 再载入存档。"},
    {"You joined with a file loaded: the host's save is coming. To play from the host's progress, go back to the title and load a save once the chat says Success.", "你带着存档加入：房主的存档马上到。想用房主进度，回标题等 Success 再载入。"},
    {"The host's save came, but this game could not switch to it (see the log): play your own save.", "房主的存档到了，但这个游戏切不过去（见日志）：先玩你自己的存档。"},
    {"The host's save could not be written (see the log): play your own save.", "房主的存档写不进去（见日志）：先玩你自己的存档。"},
    {"The host's save came damaged; it is sent again after the host's next save.", "房主的存档到了但已损坏；房主下次存档后会重发。"},
    {"The host's save could not be read (see the log): play your own save, or join again.", "房主的存档读不出来（见日志）：先玩你自己的存档，或重新加入。"},
    {"With {} players", "与 {} 人"},
    {"With {} player", "与 {} 人"},
    {"Looking for games...", "正在找房间…"},
    {"Play in a friend's game or a public game. You play on their save.", "加入朋友的房间或公开房间。你在他们的存档里游玩。"},
    {"Start a game on this PC; your friends join it. They play on your save.", "在这台电脑上创建房间，朋友加入。他们在你的存档里游玩。"},
    {"Your name, voice, chat key, controller, map.", "你的名字、语音、聊天键、手柄、地图。"},
    {"Back to the title.", "返回标题画面。"},
    {"Joins the last game you were in, with the same code, while your friend still hosts it.", "用同一个邀请码加入你上次所在的房间（朋友还开着的话）。"},
    {"Public", "公开"},
    {"Private", "私人"},
    {"Public, password", "公开，需密码"},
    {"Who can join", "谁能加入"},
    {"Code", "邀请码"},
    {"Enter a code or address", "输入邀请码或地址"},
    {"Paste a code", "粘贴邀请码"},
    {"Type an address", "输入地址"},
    {"A friend's code, or a room name, IP or PC name.   B: Back   Y: Refresh", "朋友的邀请码，或房间名、IP 或电脑名。   B：返回   Y：刷新"},
    {"The host sees it on their Your game page. Type it with the on-screen keys, or on the keyboard.", "房主会在他的开房界面看到它。用“字母”输入，或用键盘。"},
    {"Joins the game with this password.", "用这个密码加入房间。"},
    {"Your friend sends you the code from Invite a friend. Copy it, then press A here.", "朋友会在他的开房界面看到邀请码。复制后在这里按 A。"},
    {"A room name, an IP address or a PC name, typed with the on-screen keys or on the keyboard.", "房间名、IP 地址或电脑名，用“字母”输入或用键盘。"},
    {"The host's join password, if their game has one.", "房主的加入密码（如果他的房间设了的话）。"},
    {"Paste a code or type an address first.", "请先粘贴邀请码或输入地址。"},
    {"Private: friends join with the code you send. Public: listed in Join a game.", "私人：朋友用你发的邀请码加入。公开：显示在“加入房间”里。"},
    {"Your game's name in Join a game: 3 to 24 letters, digits, - or _.", "你的房间在“加入房间”里的名称：3 到 24 个字母、数字、- 或 _。"},
    {"You are in a friend's game: leave it first (Join a game).", "你在朋友的房间里：请先离开（“加入房间”）。"},
    {"Starts your game on this PC. They play on your save.", "在这台电脑上开房。他们在你的存档里游玩。"},
    {"Page {}/{}", "第 {}/{} 页"},
    {"Your friend types it after picking your game. A shows it.", "朋友选了你的房间后输入它。按 A 显示。"},
    {"For friends on your home network: copies one line they paste in Enter a code.", "给同一家庭网络的朋友：复制一行，他在“输入邀请码或地址”里粘贴。"},
    {"Only when your friend's game shows an answer code: copy it, then press A here.", "只在朋友的房间显示应答码时用：复制后在这里按 A。"},
    {"Ends your game for everyone in it. Back keeps it going.", "为房里所有人结束房间。“返回”则继续开着。"},
    {"Not started with Start Squadala: close the game and start the kit with Start Squadala.", "未通过 Start Squadala 启动：请关闭游戏，用 Start Squadala 启动工具包。"},
    {"Asking the relay...", "正在询问中转…"},
    {"No network here", "这里没有网络"},
    {"No relay set", "未设中转"},
    {"Go back to the title screen first: the saves switch there.", "先回标题画面：存档是在那里切换的。"},
    {"Leave the multiplayer game first: the saves switch with no session.", "先离开联机房间：不在房间时才切换存档。"},
    {"Multiplayer saves: load a save to play them.", "联机存档：载入一个存档来玩。"},
    {"Solo saves: load a save to play them.", "单人存档：载入一个存档来玩。"},
    {"Multiplayer saves.", "联机存档。"},
    {"Solo saves.", "单人存档。"},
    {"Multiplayer saves for now: the choice could not be kept (see the log).", "暂用联机存档：此选择未能保存（见日志）。"},
    {"Solo saves for now: the choice could not be kept (see the log).", "暂用单人存档：此选择未能保存（见日志）。"},
    {"Saves can only be switched in this game's own menu.", "存档只能在本游戏自己的菜单里切换。"},
    {"The game has not opened its saves yet.", "游戏还没打开存档。"},
    {"The multiplayer saves could not be made (see the log).", "建不了联机存档（见日志）。"},
    {"The saves could not be switched (see the log).", "存档切换不了（见日志）。"},
    {"Resync from host: only a guest in a session can ask for the host's save.", "重新获取房主存档：只有在房间里的客人能要。"},
    {"Resync from host: the host's save is already on its way.", "重新获取房主存档：房主的存档已经在路上。"},
    {"Resync from host: the host's save is coming. Go back to the title and load it once the chat says Success.", "重新获取房主存档：房主的存档马上到。回标题画面，等聊天显示 Success 再载入。"},
    {"Resync from host: the host's save is coming. Load a save once the chat says Success.", "重新获取房主存档：房主的存档马上到。等聊天显示 Success 再载入存档。"},
    {"Resync from host: this game cannot switch its save folder (see the log).", "重新获取房主存档：这个游戏切不了存档目录（见日志）。"},
    {"Co-op did not start.", "联机没有启动。"},
    {"Copy your friend's code first, then choose Paste code and join.", "先复制朋友的邀请码，再选「粘贴邀请码并加入」。"},
    {"No last game to join again: paste your friend's code.", "没有上次的房间可回：粘贴朋友的邀请码。"},
    {"The server is not up yet", "服务器还没起来"},
    {"No VPN address found", "找不到 VPN 地址"},
    {"No network address found", "找不到网络地址"},
    {"No relay is set in coop-options.ini (relay = ...), so a room name has nowhere to be found. Ask your host for their whole room@relay line and paste it.", "coop-options.ini 没设中转（relay = ...），房名找不到。向房主要 room@relay 整行。"},
    {"The clipboard could not be read: no clipboard tool. Press Ctrl+V while typing, install wl-clipboard (Wayland) or xclip (X11), or type the code.", "读不了剪贴板：装 wl-clipboard（Wayland）或 xclip（X11），或打字时按 Ctrl+V。"},
    {"The clipboard could not be read: no clipboard tool. Press Ctrl+V here, or install wl-clipboard (Wayland) or xclip (X11), then press this again.", "读不了剪贴板：装 wl-clipboard（Wayland）或 xclip（X11），或在此按 Ctrl+V。"},
    {"No clipboard here", "这里没有剪贴板"},
    {"Co-op: {} player", "联机：{} 人"},
    {"Co-op: {} players", "联机：{} 人"},
    {"Other version", "版本不同"},
    {"The answer code was taken.", "已接受应答码。"},
    {"The clipboard could not be read: copy the text again, then Paste.", "读不了剪贴板：重新复制文本，再按「粘贴」。"},
    {"The clipboard has no text.", "剪贴板里没有文字。"},
    {"The clipboard has no text this setting can take.", "剪贴板里没有这项设置能用的文字。"},
    {"No room left in this field.", "这一栏放不下了。"},
    {"That is not a value this setting can have.", "这项设置不接受这个值。"},
    {"Match type", "对战类型"},
    {"Rounds", "回合制"},
    {"Open world: Heroes play the game, Villains try to stop them; no score, no clock. Rounds: timed, a side wins.", "开放世界：英雄推进游戏，反派设法阻止；没有计分，没有时限。回合制：限时进行，分出胜负。"},
    {"The Heroes beat the game!", "英雄通关了游戏！"},
    {"The Villains stopped the Heroes!", "反派挡住了英雄！"},
    {"You are a Hero now.", "你现在是英雄。"},
    {"You are a Villain now.", "你现在是反派。"},
    {"You were taken out: you are a Villain now.", "你被击倒了：你现在是反派。"},
    {"You are a Villain once the host starts.", "房主开始后，你就是反派。"},
    {"Run into an enemy to take it over.", "撞上敌人即可附身。"},
    {"Left stick press: leave an enemy, or hop to the next Hero.", "按下左摇杆：离开敌人，或跳到下一位英雄。"},
    {"The host lowered the number of Villains: you are a Hero now.", "房主减少了反派人数：你现在是英雄。"},
    {"Heroes vs Villains is off: you are a Hero again.", "英雄对反派已关闭：你又是英雄了。"},
    {"The round is over.", "本回合结束。"},
    {"The round is over: the Heroes win.", "本回合结束：英雄获胜。"},
    {"The round is over: the Villains win.", "本回合结束：反派获胜。"},
    {"Your side won.", "你的一方赢了。"},
    {"Heroes vs Villains has started.", "英雄对反派已开始。"},
    {"Heroes vs Villains has stopped.", "英雄对反派已停止。"},
    {"Heroes vs Villains is ready for the host to start.", "英雄对反派已就绪，等房主开始。"},
    {"Heroes vs Villains is off.", "英雄对反派已关闭。"},
    {"Your game is not ready for Heroes vs Villains.", "你的游戏还没准备好英雄对反派。"},
    {"Turn Heroes vs Villains on first: Host a game, or Game modes.", "请先打开英雄对反派：在建立房间或游戏模式里。"},
    {"Spirit: stick flies, X up, B down, left stick press hops to a Hero", "灵体：摇杆飞行，X 上升，B 下降，按下左摇杆跳到英雄"},
    {"Spirit: A goes up a ladder or through a crawlspace", "灵体：A 爬梯子或钻洞"},
    {"Starts it with nobody else, to try it.", "不用别人，独自开始试玩。"},
    {"teleport: that is you", "传送：那就是你"},
    {"teleport: nobody else is here", "传送：这里没有别人"},
    {"teleport: could not move Link (no Link yet, or boss rooms are off: LICHII_COOP_BOSS=0)", "传送：没能移动林克（还没有林克，或关了 BOSS 房间：LICHII_COOP_BOSS=0）"},
    {"teleport: the game did not start the map change; stand on firm ground (not in the air or the water) and type /teleport again", "传送：游戏没有开始换地图；站在实地上（别在空中或水里）再输一次 /teleport"},
    {"The text was longer than this setting takes ({}): the end was left out.", "文本比这项设置能放的长（{}）：末尾被截掉了。"},
    {"That text is longer than this setting takes ({}): nothing was changed.", "文本比这项设置能放的长（{}）：没有改动。"},
    {"Microphone", "麦克风"},
    {"New Game+", "新游戏+"},
    {"Saves", "存档"},
    {"New Game+ off.", "新游戏+：关"},
    {"New Game+ {}: start a new file to play it (your hearts carry over).", "新游戏+ {}：开个新存档才能玩（心数会带过去）。"},
    {"Left and Right: less or more of it, {} a press (0 to 255).", "左右键：调小或调大，每按一次 {}（0 到 255）。"},
    {"The microphone your voice is recorded from. Default: the one set in Longshot. Left and Right change it.", "录音用的麦克风。默认跟随游戏设置的麦克风；陶笛也用它。左右键试选。"},
    // (0.11.8's screens, DrHammer79's PR #308: the Multiplayer page, co-op's menu, the Original game switch)
    {"Co-op failed", "联机失败"},
    {"Turned away", "被拒"},
    {"Turned away: the help says why.", "被拒：原因见说明。"},
    {"Starting to host...", "正在开房…"},
    {"Browse games", "浏览房间"},
    {"Settings and look", "设置与外观"},
    {"Hosting: {}", "房间中：{}"},
    {"just you", "只有你"},
    {"This network", "本网络"},
    {"Change join password", "更改加入密码"},
    {"Could not start", "没能开始"},
    {"Refresh", "刷新"},
    {"None match the search or Show", "没有符合搜索或“显示”的房间"},
    {"Online", "在线"},
    {"Forward the port to this PC", "把端口转发到这台电脑"},
    {"Only this network can join", "只有本网络能加入"},
    {"Strict router: try a relay", "路由器严格：试试中转"},
    {"Room", "房间"},
    {"Invite code", "邀请码"},
    {"Coming...", "即将生成…"},
    {"Players in", "已加入人数"},
    {"None", "无"},
    {"Hidden", "已隐藏"},
    {"Asking to join", "申请加入"},
    {"List my room", "公开列出我的房间"},
    {"Auto-rejoin", "自动重连"},
    {"Match the host's mods", "与房主模组一致"},
    {"On: joining uses the host's gameplay mods, yours return after. Public games need it.", "开启：加入时使用房主的玩法模组，之后换回你的。公开房间需要开启。"},
    {"The arena: a sealed room, or Hyrule Field at dusk if your story has reached it.", "竞技场：封闭的房间；剧情到了以后，也可选黄昏的海拉鲁平原。"},
    {"Trying...", "重试中…"},
    {"Release", "版本"},
    {"Join password", "加入密码"},
    {"New join password", "新的加入密码"},
    {"Relay", "中转"},
    {"Search", "搜索"},
    {"Your room name", "你的房间名"},
    {"Room name", "房间名"},
    {"Letter", "字母"},
    {"Delete", "删除"},
    {"Space", "空格"},
    {"Open games", "可加入的房间"},
    {"This version", "同一版本"},
    {"All games", "全部房间"},
    {"Most players", "人多的在前"},
    {"Fewest players", "人少的在前"},
    {"Name", "按名称"},
    {"Your join password: friends type it with your room name or address. A shows it in groups of five, A again hides it. Share it in DMs only.", "你的加入密码：朋友输入房间名或地址时一起填。按A五字一组显示，再按隐藏。"},
    {"Allow", "放行"},
    {"Refuse", "拒绝"},
    {"A new join password; Enter gives it to your game. Players who join from now on need it; players already in stay. 6 to 128 characters, no spaces.", "新加入密码，输入后回车。之后加入的人需要它；不能有空格，最多 128 字符。"},
    {"In your friend's game", "在朋友的房间里"},
    {"Joining your friend's game", "正在加入朋友的房间"},
    {"Room or address", "房间或地址"},
    {"The host's room name, IP address or PC name. With one copied, press this to paste it.",
     "房主的房间名、IP 地址或电脑名。已复制邀请码或地址？按此项即可粘贴。"},
    {"The host's join password: they see it on their Your game page (Who can join).", "房主的加入密码：房主在自己的联机页能看到。"},
    {"Type the room name or address first.", "先输入房间名或地址。"},
    {"List", "列表"},
    {"Only the games whose name, or whose host's name, holds these letters.", "只显示名称或房主名字里含有这些字的房间。"},
    {"Show", "显示"},
    {"All games; only those you can join (your version, not full); or all of your version.", "全部房间；只显示你能加入的（同一版本，还有空位）；或同一版本的全部房间。"},
    {"Sort", "排序"},
    {"The most players first, the fewest first, or by name.", "人多的在前、人少的在前，或按名称。"},
    {"Ask again", "重新获取"},
    {"Asks the relay for its public rooms again.", "重新向中转获取公开房间。"},
    {"Forgets the games heard and listens again: the ones still hosting come back within 2 seconds.", "忘掉已发现的房间并重新监听：仍在开的房间 2 秒内会回来。"},
    {"Fills in the Join page with this game: then Join (with its password, if it asks one).", "把这个房间填进加入页：然后按加入（如果要密码就输入）。"},
    {"This game is full, or runs another version of co-op.", "这个房间满了，或者用的是另一个联机版本。"},
    {"The relay that finds rooms. Type another (host or host:port); empty: ours.", "按名称找房间、列出公开房间的中转。清空用套件内置的；也可填 主机 或 主机:端口。"},
    {"The name friends type to join: 3 to 24 letters, digits, - or _. Empty: a join code.", "开房时房间在中转上的名称：3 到 24 个字母、数字、- 或 _。留空则用邀请码。"},
    {"On: Browse games lists your named room. Off: friends need its name.", "开启：“浏览房间”会列出你命名的房间。关闭：朋友要知道房间名。"},
    {"Joins your last friend's game again by itself: after the game starts or the connection drops.", "自动重进上次朋友的房间：启动几秒后、以及没离开却断线时。关闭则手动。"},
    {"Damage taken", "受到伤害"},
    {"How much of an enemy's hit your own Link takes. Only yours: nobody else changes.", "你的林克受到敌人攻击时承受多少。只影响你自己。"},
    {"Saves, New Game+, the original game, Auto-rejoin and Damage taken.", "存档、New Game+、原版游戏、自动重连和受到伤害。"},
    {"Password on this network", "本网络要密码"},
    {"Not needed", "不需要"},
    {"Needed", "需要"},
    {"Not needed: on your network, VPN or tunnel no password. Only if you trust it.", "不需要：内网玩家不加密码即可加入。只在你信任的网络用（VPN/端口转发也算）。"},
    {"Original game", "原版游戏"},
    {"From the next start: no co-op, looks or mods; saves are kept. Undo it in F1.", "下次启动起，联机与附加项全部关闭，游戏回到原样；存档不受影响，F1 里可改回。"},
    {"Relay: host or host:port (letters, digits, . and -; a port from 1 to 65535). It was not changed.", "中转：主机或 主机:端口（字母、数字、. 和 -；端口 1 到 65535）。没有改动。"},
    {"Room name: 3 to 24 letters, digits, - or _. It was not changed.", "房间名：3 到 24 个字母、数字、- 或 _。没有改动。"},
    {"Nothing to paste: copy the room name or address first. You can also type it.", "没有可粘贴的：先复制房间名或地址。也可以直接输入。"},
    {"The name the other players see over your Link and in the chat: 1 to 16 characters.", "其他玩家在你的林克头上和聊天里看到的名字：1 到 16 个字符。"},
    {"Start the game again to finish: {}", "重启游戏即可完成：{}"},
    {"it comes back as the original game.", "它会以原版游戏回来。"},
    {"co-op and its extras come back.", "联机和附加功能会回来。"},
    {"Co-op, its menus, Link's look, the pack and mods are all off.", "联机、它的菜单、林克的外观、资源包和模组全部关闭。"},
    {"Co-op and its extras are on.", "联机和附加功能已开启。"},
    {"Turn it off and start the game again to have co-op and the extras back.", "关掉它并重启游戏，联机和附加功能就会回来。"},
    {"Everything this kit adds stays off: the game plays as it came. Your saves are not touched.", "这个套件加的东西全部关闭：游戏按原样运行。你的存档不受影响。"},
    {"It counts from the next start.", "从下次启动起生效。"},
    {"Co-op stopped", "联机已停止"},
    {"You cannot join that game again.", "你不能再加入那个房间。"},
    {"Check the room and the join password, then Join again.", "检查房间和加入密码，然后重新加入。"},
    {"New join password: players who join from now on need it.", "新的加入密码：之后加入的玩家需要它。"},
    {"The join password was not changed.", "加入密码没有改动。"},
    {"Not sent: co-op is not connected.", "没有发送：联机未连接。"},
    {"No game found on this network. Pick one in Browse games, or host one.", "本网络没有找到房间。在“浏览房间”里选一个，或者自己开房。"},
    {"Host or Join to play together again.", "开房或加入，就能再一起玩。"},
    {"VPN line", "VPN 那一行"},
    {"network line", "同一网络那一行"},
    {"Search: {}", "搜索：{}"},
    {"Show: {}", "显示：{}"},
    {"Sort: {}", "排序：{}"},
    {"Room or IP: {}", "房间或IP：{}"},
    {"To: {}", "目标：{}"},
    {"Again: kick {}", "再点：踢出 {}"},
    {"Again: ban {}", "再点：封禁 {}"},
    {"Join (port {})", "加入（端口 {}）"},
    {"Forward UDP {} to this PC", "把 UDP {} 转发到这台电脑"},
    {"This network ({})", "本网络（{}）"},
    {"Turns {} away. They can ask again.", "拒绝 {}。对方可以再申请。"},
    {"{} asks to join your game. Lets them in.", "{} 申请加入你的游戏。放行。"},
    {"{} asks to join your game.", "{} 申请加入你的游戏。"},
    // design-host-approval-unanswered P2: the host's held knock line (CoopLobbyTab::KnockBanner)
    {"{} asks to join. Open the menu (-) to answer.", "{} 申请加入。打开菜单（-）来回应。"},
    {"{} asks to join.", "{} 申请加入。"},
    {"{} and {} more ask to join. Open the menu (-) to answer.", "{} 和另外 {} 人申请加入。打开菜单（-）来回应。"},
    {"{} and {} more ask to join.", "{} 和另外 {} 人申请加入。"},
    {"{} asks for a password", "{} 需要密码"},
    {"NG+ {}", "NG+ {}"},
    {"Could not write {}.", "写不了 {}。"},
    {"Turned away: {}", "被拒：{}"},
    {"Your name is in use in that game: joined with{} after it.", "你的名字在那个房间里已被使用：已在后面加上{}加入。"},
    {"Letting {} in.", "正在放行 {}。"},
    {"{} was turned away.", "已拒绝 {}。"},
    {"No {} yet", "还没有 {}"},
    {"Copied the {}", "已复制 {}"},
    {"Joining {}...", "正在加入 {}…"},
    {"Pasted: {} characters.", "已粘贴：{} 个字符。"},
    {"Letter: < {} >", "字母：< {} >"},
    {"No PC called {} was found. To join a room by its name, set a relay first: Co-op Settings, Relay. Or type the host's IP address.", "没找到叫 {} 的电脑。按名加入需先设中转（联机设置 > 中转），或填房主 IP。"},
    {"Room {}: friends type it in Join a game (IP address), with your join password.", "房间 {}：朋友在“加入房间”（IP 地址）里输入它，再加上你的加入密码。"},
    // (0.11.9, ui-tabs: the - menu tabs, Customize Eyes and Hair, the colour mixer)
    {"Eyes", "眼睛"},
    {"Hair", "头发"},
    {"The colour of the eyes, on your Link and seen by the other players.", "眼睛的颜色，在你的林克身上，其他玩家也看得到。"},
    {"The colour of the hair and the brows, on your Link and seen by the other players.", "头发和眉毛的颜色，在你的林克身上，其他玩家也看得到。"},
    {"Link", "林克"},
    {"Shields", "盾牌"},
    {"Swords", "剑"},
    {"Boots and gauntlets", "靴子与护手"},
    {"Cap Trim", "帽子饰边"},
    {"Eye Colour", "眼睛颜色"},
    {"Hair Colour", "头发颜色"},
    // (npc-customize: a Character Select character's own Customize page)
    {"Character", "角色"},
    {"Clothing Colour", "衣服颜色"},
    {"Clothing Colour 2", "衣服颜色 2"},
    {"Clothing Colour 3", "衣服颜色 3"},
    {"Equipment", "装备"},
    {"Shown", "显示"},
    {"Left and Right change it.", "左右键切换。"},
    {"The colour of your character's hair and brows. The other players see it too.", "你的角色的头发和眉毛的颜色，其他玩家也看得到。"},
    {"The colour of your character's eyes. The other players see it too.", "你的角色的眼睛的颜色，其他玩家也看得到。"},
    {"Your character's sword, shield and other gear shown or hidden.", "显示或隐藏你的角色的剑、盾牌和其他装备。"},
    {"Hylian Shield Frame", "海利亚之盾边框"},
    {"Y: page", "Y：翻页"},   // (Character Select's Customize screen's title, more than one page)
    {"A: Fine-tune", "A：调色"},
    {"Master Sword Hilt", "大师之剑剑柄"},
    {"Hue", "色相"},
    {"Saturation", "饱和度"},
    {"Brightness", "亮度"},
    {"Customize", "自定义"},
    {"This character has no colour options", "这个角色没有颜色选项"},
    {"Characters tab", "角色标签页"},
    {"{} degrees", "{} 度"},
    {"Left and Right: round the colour wheel, {} degrees a press (red, yellow, green, cyan, blue, magenta, red).", "左右键：沿色轮转动，每按一次 {} 度（红、黄、绿、青、蓝、品红、红）。"},
    {"Left and Right: from grey (0%) to the full colour (100%), {}% a press.", "左右键：从灰色（0%）到全彩（100%），每按一次 {}%。"},
    {"Left and Right: from black (0%) to the brightest (100%), {}% a press.", "左右键：从黑色（0%）到最亮（100%），每按一次 {}%。"},
    {"{} (page {} of {})", "{}（第 {}/{} 页）"},
    {"Your game", "你的房间"},
    {"Leave this game first (Your game page).", "请先离开（“你的房间”页）"},
    {"Leave this game first.", "请先离开这个房间。"},
    {"Your game: {} asks", "你的房间：{} 申请加入"},
    {"Your game: {} ask", "你的房间：{} 人申请加入"},
    {"Find a game", "找房间"},
    {"Co-op failed: why", "联机失败：原因"},
    {"Co-op settings", "联机设置"},
    {"Host settings", "房间设置"},
    {"{} (host)", "{}（房主）"},
    {"Controls", "操作"},
    // Difficulty in Co-op settings, /difficulty and the Commands page's new lines (row 226)
    {"Difficulty", "难度"},
    {"Automatic", "自动"},
    {"Enemy life", "敌人生命"},
    {"Enemy damage", "敌人伤害"},
    {"Enemies", "敌人数量"},
    {"Level", "难度等级"},
    {"Scale with players", "随人数提升"},
    {"On: the level grows as more players join. Off: the level's own values, whoever joins or leaves.", "开：人越多，难度越高。关：固定为所选难度，不随人数变化。"},
    {"Only the host can change it.", "只有房主能更改。"},
    {"How much life enemies have: 25% to 500% of the game's, in steps of 25.", "敌人的生命：游戏原本的 25% 到 500%，每次 25。"},
    {"Damage enemies deal to players: 25% to 400% of the game's.", "敌人对玩家造成的伤害：游戏原本的 25% 到 400%，每次 25。"},
    {"Boss life", "BOSS 生命"},
    {"Boss damage", "BOSS 伤害"},
    {"Life bosses have: 25% to 500%. Equal to Enemy life, it follows it.", "BOSS 的生命：25% 到 500%。和敌人生命相同时会跟着它变。"},
    {"Damage bosses deal: 25% to 400%. Equal to Enemy damage, it follows it.", "BOSS 造成的伤害：25% 到 400%。和敌人伤害相同时会跟着它变。"},
    {"In force: enemies", "当前：敌人"},
    {"In force: bosses", "当前：BOSS"},
    {"Boss life / damage now. A boss fight keeps the values it had at the boss's first hit.", "当前 BOSS 的生命 / 伤害。BOSS 战沿用第一次打中 BOSS 时的数值。"},
    {"Custom values", "自定义数值"},
    {"Your own values: enemy life, damage and number, and boss life and damage.", "自己设数值：敌人的生命、伤害和数量，以及 BOSS 的生命和伤害。"},
    {"How many enemies: 100% as in the game, 200% double, up to 300%.", "敌人数量：100% 是游戏原本的，200% 每个旁边多一个，最多 300%，每次 25。"},
    {"This game's server does not say a difficulty: enemies as in the game.", "这个房间的服务器没有给出难度：敌人和原版一样。"},
    {"Only the host can change the difficulty, while hosting.", "只有正在开房的房主能更改难度。"},
    {"The host only: how long a downed player waits for a revive, 10 to 240 seconds.", "仅房主：倒地的玩家等待救起的时间，10 到 240 秒。"},
    {"The host only: how long B is held to revive, 0.5 to 10 seconds (halves allowed).", "仅房主：救起时要按住 B 多久，0.5 到 10 秒（可以用半秒）。"},
    {"The host only: the hearts a revived player gets (halves allowed).", "仅房主：被救起的玩家得到几颗心（可以用半颗）。"},
    {"difficulty: the server has not said it yet", "难度：服务器还没有给出"},
    {"difficulty: only the host can change it", "难度：只有房主能更改"},
    {"difficulty: /difficulty auto, easy, normal or hard, /difficulty scale on or off, or /difficulty custom <life> <damage> <enemies> (life 25-500, damage 25-400, enemies 100-300, steps of 25)", "难度：/difficulty auto、easy、normal 或 hard，/difficulty scale on 或 off，或 /difficulty custom <生命> <伤害> <敌人数量>（生命 25-500，伤害 25-400，敌人数量 100-300，每次 25）"},
    // The help of every co-op row the - page shows (help-lines, 0.11.10)
    {"Co-op's own menu: what co-op is doing now, with Host, Join, Stop and Leave.",
     "联机自己的菜单：当前状态，以及创建、加入、停止、离开。"},
    {"Copies your game's room name or code. Send it to your friends so they can join.",
     "复制你房间的名称或邀请码，发给朋友就能加入。"},
    {"Lets in the first player who asks to join your game.",
     "让第一个请求加入的玩家进入你的房间。"},
    {"Starts hosting a game on this PC now. Your friends play on your save.",
     "现在在这台电脑上开房。朋友用你的存档游玩。"},
    {"Pastes the answer code a friend sent you back, so they can come in.",
     "粘贴朋友发回的应答码，让他进入。"},
    {"Copies this game's answer code. Send it to the host so they can let you in.",
     "复制本游戏的应答码，发给房主让他放你进去。"},
    {"Everyone in the game. Pick a player to see what you can do.",
     "房间里的所有人。选一名玩家查看可用操作。"},
    {"Players who ask to join your game: let them in or refuse them.",
     "请求加入你房间的玩家：放行或拒绝。"},
    {"Back to the rows before. B does the same.",
     "返回上一级。按 B 效果相同。"},
    {"Refuses the first player who asks to join your game.",
     "拒绝第一个请求加入的玩家。"},
    {"Joins with the code you copied. You play on the host's save; yours are not touched.",
     "用你复制的邀请码加入。你在房主的存档上游玩，自己的存档不动。"},
    {"Joins the last game you played in again.",
     "再次加入你上次玩的房间。"},
    {"Copies your address on this network. Friends paste it in Join a game's Room row.",
     "复制同一网络的朋友用来加入你的连接信息。"},
    {"Copies your address on your VPN. Friends paste it in Join a game's Room row.",
     "复制 VPN 里的朋友用来加入你的连接信息。"},
    {"The next page of players.",
     "下一页玩家。"},
    {"The host's controls for this player: mute them for everyone, kick or ban.",
     "房主对这名玩家的操作：为所有人静音、踢出或封禁。"},
    {"Takes you to this player.",
     "传送到这名玩家身边。"},
    {"Mutes this player's voice for you only, or lets you hear it again.",
     "只为你静音这名玩家的语音，或重新听到。"},
    {"Hides this player's chat for you only, or shows it again.",
     "只为你隐藏这名玩家的聊天，或重新显示。"},
    {"Mutes this player's voice for everyone, or unmutes it.",
     "为所有人静音这名玩家的语音，或取消静音。"},
    {"Mutes this player's chat for everyone, or unmutes it.",
     "为所有人屏蔽这名玩家的聊天，或取消屏蔽。"},
    {"Type the room name your friend gave you, or their address (192.168.1.5:27510).",
     "输入朋友给你的房间名称。"},
    {"Type the game's join password, if it has one.",
     "输入房间的加入密码（如果有）。"},
    {"Joins that room with the password typed.",
     "用输入的密码加入该房间。"},
    {"This game: type its join password if it has one, then join.",
     "这个房间：有密码就先输入，然后加入。"},
    {"Joins this game with the password typed.",
     "用输入的密码加入这个房间。"},
    {"The next page of games.",
     "下一页房间。"},
    {"When on, co-op joins the game again by itself if the connection drops.",
     "开启后，连接断开时联机会自动重新加入房间。"},
    {"Shows your game's join password, or hides it again.",
     "显示你房间的加入密码，或重新隐藏。"},
    {"Type a new join password, at least 6 characters. Players who join from now on need it.",
     "输入新的加入密码。之后加入的玩家需要它。"},
    {"Type the port your game uses when you host. Hosting starts again on it.",
     "输入你开房时使用的端口。房间会在该端口重新开启。"},
    {"Type the relay's address to see its public rooms. It is saved.",
     "输入中继的地址以查看它的公开房间。会被保存。"},
    {"Type words to find rooms with them in their names.",
     "输入文字，查找名称中含有它的房间。"},
    {"Lists the games on your network.",
     "列出你网络里的房间。"},
    {"Lists the public rooms online.",
     "列出在线的公开房间。"},
    {"Looks for games again.",
     "重新查找房间。"},
    {"When on, your game's room is listed online while you host, so anyone can find it.",
     "开启后，你开房时房间会列在网上，任何人都能找到。"},
    {"Switches between the public rooms online and the games on your network.",
     "在线上公开房间和本网络房间之间切换。"},
    {"Which games the list shows: all, open ones, or this version only.",
     "列表显示哪些房间：全部、开放的，或仅此版本。"},
    {"The list's order: most players, fewest players, or by name.",
     "列表的顺序：人数最多、人数最少，或按名称。"},
    {"Type the room name your game has when you host. It is saved.",
     "输入你开房时的房间名称。会被保存。"},
    {"This page's rows are on the list. Right or A to pick one.",
     "这一页的选项在右边的列表里。按右或 A 选择。"},
    // (the port's state on the details list, the "(you)" after the own name,
    // the turned-away line's endings: pieces of lines the module composes)
    {"open", "开放"},
    {"shut", "未开放"},
    {" Leave.", " 请先离开。"},
    {" Leave, then join again.", " 请先离开，稍后再加入。"},
    {"{}  < {} of {} >", "{}  < {}/{} >"},

    // D-pad directions page (Settings > Controls > D-pad)
    {"D-pad", "十字键"},
    {"L + D-pad", "L + 十字键"},
    {"Standard", "默认"},
    {"Age", "年龄"},
    {"Child", "幼年"},
    {"Adult", "成年"},
    {"Buttons", "按键"},
    {"Up", "上"},
    {"Down", "下"},
    {"Left", "左"},
    {"Right", "右"},
    {"Mask or Lens", "面具或真实之镜"},
    {"Navi", "娜薇"},
    {"Nothing", "无"},
    {"Magic Beans", "魔法豆"},
    {"Bottle 1", "瓶子 1"},
    {"Bottle 2", "瓶子 2"},
    {"Bottle 3", "瓶子 3"},
    {"Bottle 4", "瓶子 4"},
    {"Keaton Mask", "基顿面具"},
    {"Skull Mask", "骷髅面具"},
    {"Spooky Mask", "恐怖面具"},
    {"Bunny Hood", "兔子头巾"},
    {"Goron Mask", "哥隆面具"},
    {"Zora Mask", "佐拉面具"},
    {"Gerudo Mask", "格鲁德面具"},
    {"Mask of Truth", "真实面具"},
    {"What the D-pad does as a child and as an adult, also with L held.", "设置幼年和成年时十字键各方向的功能，按住 L 还有四个。"},
    {"Left and Right (or A) turn the page of Controls.", "左右键（或 A）翻到操作的另一页。"},
    {"Child and adult Link each have their own directions.", "幼年和成年林克各有自己的方向设置。"},
    {"Used with L held. Once one is set, R opens the item choice at this age, not L.", "L + 十字键：按住 L 时的另外四个。本年龄设了其中一个后，道具选择改用 R 打开，不再用 L。"},
    {"An action or item, used at once on ZR. The D-pad picture shows only Navi here.", "动作或已有的道具：放到 ZR 并立即使用。游戏的十字键图案在这一格只能画娜薇，其他的不显示。"},
    {"An action or item, used at once on ZR. Navi keeps one direction without L.", "动作或已有的道具：放到 ZR 并立即使用。娜薇总会保留一个不按 L 的方向。"},
    {"Navi must keep one direction. Put her on another one first, then change this one.", "娜薇必须保留一个方向。请先把她放到别的方向，再改这一个。"},
    // the rows and shorter helps of 0.15.2 (Race goal, Multiplayer fights, Hide and seek, Heroes vs Villains)
    {"Hide and seek", "捉迷藏"},
    {"Villains hide as enemies. A Hero's hit on a real enemy costs half a heart.", "反派扮成敌人躲藏，英雄来找。英雄打到真正的敌人会失去半颗心。"},
    {"Every value: match type, lives, respawns, ambush protection, Malice, names.", "所有数值：比赛类型、命数、重生、防伏击保护、恶意和名字。"},
    {"Everyone counts down 3, 2, 1, then one clock runs. Medallions are said as they are won.", "所有人一起倒数 3、2、1，然后共用一个计时。获得徽章时会通报。"},
    {"For one stick: with a ranged item out, the left stick aims. Inverted: up is down.", "给单摇杆手柄用：拿出远程道具时，左摇杆用来瞄准。反向：上下颠倒。"},
    {"Ganon", "加农"},
    {"Hero: you play Link. Villain: a spirit who takes over an enemy by running into it.", "英雄：扮演林克。反派：幽魂，撞上敌人即可附身。"},
    {"How tough the enemies are for everyone: Easy, Normal, Hard or Custom.", "所有人的敌人强度：简单、普通、困难或自定义。"},
    {"Multiplayer fights", "多人战斗"},
    {"On: set it up here; Start puts it in force. Villains are spirits who take over enemies.", "开：在这里准备，按“开始”后生效。反派是能附身敌人的幽魂。"},
    {"Open world: Villains try to stop the Heroes, no clock. Rounds: timed, a side wins.", "开放世界：反派设法阻止英雄，没有时限。回合制：限时进行，分出胜负。"},
    {"Players pick: each picks a side. Host assigns: the host sets them on the rows below.", "玩家自选：各人自选阵营。房主分配：房主在下面各行设定。"},
    {"Race goal", "竞速目标"},
    {"Race mode is on: turn it off first (stop hosting too if you host the race).", "竞速模式已开启：请先关闭（如果竞速房间是你开的，还要停止开房）。"},
    {"Says the Heroes vs Villains round: the time left, or who won. Open world has no rounds.", "报告英雄对反派的本回合：剩余时间或胜方。开放世界没有回合。"},
    {"Says whether this game's fights have their multiplayer changes.", "报告本房间的战斗是否使用多人改动。"},
    {"Six medallions", "六枚徽章"},
    {"Start race", "开始竞速"},
    {"Stops Heroes vs Villains for everyone. The setup and the sides are kept.", "为所有人停止英雄对反派。设置和阵营会保留。"},
    {"The host only, in Rounds: starts a round for everyone, or ends it with no winner.", "仅房主，回合制时：为所有人开始一回合，或结束它而不分胜负。"},
    {"The host only: turns the fights' multiplayer changes on or off, from the next fight.", "仅房主：开启或关闭战斗的多人改动，从下一场战斗起生效。"},
    {"This week's Trial", "本周试炼"},
    {"Villains at once (1 to 15). Automatic: one for two Heroes. Lowered: the newest go.", "同时的反派人数（1 到 15）。自动：每两名英雄一名。调低时，最新的反派变回英雄。"},
    {"What ends each player's race in the next one you start.", "你下次开始的竞速中，每位玩家达成什么算完成。"},
    {"Whole world: play where you are. A dungeon: Start takes everyone there.", "整个世界：在原地游玩。迷宫：开始时把所有人带到那里。"},
    // ---- A390: the rows the walk of every menu found still in English (tests/hookshot/i18n_walk_test.cpp) ----
    {"A colour for each part of your gear. Left and Right try colours; A picks your own.", "装备的每个部分都能换颜色。左右键试颜色；按 A 自选。"},
    {"A raise by time", "定时升起"},
    {"A room name, or the host's IP address or PC name, with its port and the join password.", "房间名，或房主的 IP 地址或电脑名，加上端口和加入密码。"},
    {"A search, what to show and the order, and Refresh.", "搜索、显示内容和排序，以及刷新。"},
    {"After first hit", "首次命中后"},
    {"Aim with the left stick", "用左摇杆瞄准"},
    {"All open", "全部开放"},
    {"Ambush protection", "防伏击保护"},
    {"Answers the last player who wrote to you alone.", "只回复最后给你发私信的玩家。"},
    {"Anyone (public list)", "任何人（公开列表）"},
    {"Anyone joins, no password; your address stays hidden. Players can change your save.", "任何人都能加入，无需密码；你的地址保持隐藏。玩家可以改动你的存档。"},
    {"Applies at your next Host: stop hosting, then start again. This game: Off.", "下次开房时生效：先停止开房，再重新开始。本房间：关。"},
    {"Applies at your next Host: stop hosting, then start again. This game: On.", "下次开房时生效：先停止开房，再重新开始。本房间：开。"},
    {"Arena", "竞技场"},
    {"As a Villain's spirit: raises one more of the enemy beside you, as Y does.", "化为反派之魂时：像按 Y 一样，在身旁再召出一只敌人。"},
    {"As a child", "童年时"},
    {"As an adult", "成年时"},
    {"Ask about new players", "新玩家需询问"},
    {"Asks the host's game for its state again, when yours looks out of step.", "当你的游戏看起来不同步时，向房主重新索取游戏状态。"},
    {"Auto", "自动"},
    {"Auto: own monitor each if there are enough, else shared. Used when you press Start or Place the windows.", "自动：显示器够用就每人一台，否则共用。按“开始”或“摆放窗口”时使用。"},
    {"Banners and fanfares", "横幅和号角声"},
    {"Body", "身体"},
    {"Bonus life", "额外复活机会"},
    {"Cap trim on hoods", "兜帽镶边用帽饰色"},
    {"Casual", "休闲"},
    {"Character by age", "按年龄选角色"},
    {"Checking...", "检查中……"},
    {"Checklist", "准备清单"},
    {"Choose who is who, check every player, then Start it for everyone.", "分配好身份，检查每位玩家，然后为所有人开始。"},
    {"Coat", "毛色"},
    {"Come back where I left", "回到离开时的位置"},
    {"Connection", "连接"},
    {"Copies the invite code your friends paste in Join a game.", "复制邀请码，让朋友在“加入房间”里粘贴。"},
    {"Copy address", "复制地址"},
    {"Copy address: VPN", "复制地址：VPN"},
    {"Copy address: network", "复制地址：本地网络"},
    {"Copy setup", "复制设置"},
    {"Counts as engaged", "算作交战"},
    {"Earned", "需解锁"},
    {"Elsewhere: talk or read a sign within a minute to go. Not in cutscenes or boss fights.", "其他地方：一分钟内与人交谈或读告示牌即可前往。过场动画或 Boss 战中不行。"},
    {"Ends your game for everyone in it (asks first).", "为所有人结束你的房间（会先确认）。"},
    {"Enemy hearts", "敌人红心"},
    {"Epona", "艾波娜"},
    {"Epona: Coat", "艾波娜：毛色"},
    {"Epona: Mane and tail", "艾波娜：鬃毛和尾巴"},
    {"Epona: Saddle", "艾波娜：马鞍"},
    {"Epona: Eyes", "艾波娜：眼睛"},
    {"Every part back to the game's own colours.", "所有部分恢复游戏原本的颜色。"},
    {"Feat rewards", "成就奖励"},
    {"Feats", "成就"},
    {"Fight lock time", "战斗锁定时间"},
    {"Fill my part", "准备好我的部分"},
    {"For a controller with one stick: while the slingshot, bow, boomerang, hookshot or longshot is out, the left stick aims instead of moving Link. Inverted: up and down swapped while aiming. Off: the left stick always moves Link.", "给单摇杆手柄用：拿出弹弓、弓、回旋镖、钩爪或长钩爪时，左摇杆用来瞄准而不是移动林克。反向：瞄准时上下颠倒。关：左摇杆始终移动林克。"},
    {"For friends on your home network: copies one line with this PC's address.", "给家里同一网络的朋友：复制一行带本机地址的内容。"},
    {"Free", "自由"},
    {"Free: windows as the game opens them. Used when you press Start or Place the windows.", "自由：窗口按游戏打开时的样子。按“开始”或“摆放窗口”时使用。"},
    {"Friendly fire", "队友伤害"},
    {"Friends", "朋友"},
    {"Friends join with your code or room name and the password. Nobody else can.", "朋友用你的邀请码或房间名加密码加入。其他人无法加入。"},
    {"Friends with the code", "有邀请码的朋友"},
    {"Friends: Join a game, Paste code", "朋友用邀请码加入"},
    {"Game modes", "游戏模式"},
    {"Game rules", "游戏规则"},
    {"Games near you", "附近的房间"},
    {"Games on this PC", "本机上的游戏"},
    {"Ganon's Tower", "加农之塔"},
    {"Get Heroes vs Villains ready: sides, rules, then Start once everyone is in.", "准备英雄对反派：分边、规则，等所有人进来后开始。"},
    {"Glow", "光晕"},
    {"Go", "开始"},
    {"Hearts for a banish", "驱逐可得红心"},
    {"Hero", "英雄"},
    {"Hero respawns", "英雄重生"},
    {"Heroes vs Villains", "英雄对反派"},
    {"Host only, with Sides: Host assigns. /side #2 villain picks by number.", "仅房主可用，分边为“房主指定”时：/side #2 villain 按编号指定。"},
    {"How many games run on this PC, this one included: a player and a controller each (2 to 4). This game is player 1 with controller 1 and the keyboard.", "本机运行几个游戏（含本游戏）：每个一名玩家和一个手柄（2 到 4）。本游戏是 1 号玩家，用 1 号手柄和键盘。"},
    {"How many may be Villains at once (1 to 15). Automatic: one for every two Heroes. Lowered: the newest Villains become Heroes.", "同时最多几名反派（1 到 15）。自动：每两名英雄一名反派。调低时，最新的反派会变回英雄。"},
    {"How many taken enemies a Villain may lose (1 to 20, or Unlimited).", "一名反派最多可以失去几个附身的敌人（1 到 20，或无限）。"},
    {"How tough the enemies are: Easy, Normal, Hard or Custom, scaled with the players or not.", "敌人强度：简单、普通、困难或自定义，可选是否按人数缩放。"},
    {"Inverted", "反向"},
    {"Invite a friend", "邀请朋友"},
    {"Item pickups", "拾取物"},
    {"Joins a friend's game with their code. You play on their save; yours are not touched.", "用邀请码加入朋友的房间。玩的是对方的存档；你的存档不会被改动。"},
    {"Keep 16:9 (black bars)", "保持 16:9（黑边）"},
    {"Kit", "套装"},
    {"Layout", "布局"},
    {"Leather and boots", "皮革和靴子"},
    {"Leave game first", "请先离开房间"},
    {"Changes to the other side when Heroes vs Villains is on.", "开启英雄对反派时，切换到另一方。"},
    {"On: get it ready here, then Start puts it in force for everyone. A Villain is a spirit no enemy sees: it takes over an enemy by touch and fights the Heroes.", "开：在这里准备好，再按开始，对所有人生效。反派是敌人看不见的幽灵：碰到敌人就附身，和英雄战斗。"},
    {"The host only: starts Heroes vs Villains with one player, as a test.", "仅房主：用一名玩家开始英雄对反派，用于测试。"},
    {"Your Link plays a gesture everyone sees. Moving stops it.", "你的林克做一个大家都能看到的动作。移动即停止。"},
    {"Leave, hop", "离开、跳转"},
    {"Leaves the game; the player in it longest hosts it then (asks first).", "离开房间；在场最久的玩家接任房主（会先确认）。"},
    {"Leaves your friend's game (asks first).", "离开朋友的房间（会先确认）。"},
    {"Leaves your friend's game and returns to the title screen and your own saves.", "离开朋友的房间，回到标题画面和你自己的存档。"},
    {"Left and Right (or A) turn the page of Heroes vs Villains values.", "左右键（或 A）翻看英雄对反派的数值页。"},
    {"Left and Right (or A) turn the page of feats.", "左右键（或 A）翻看成就页。"},
    {"Left and Right (or A) turn the page: the setup, the players, the checklist.", "左右键（或 A）翻页：设置、玩家、准备清单。"},
    {"Left and Right try colours. A: mix your own.", "左右键试颜色。按 A：自己调色。"},
    {"List options", "列表选项"},
    {"Lists the emotes.", "列出表情动作。"},
    {"Local co-op hosts a game of its own.", "本机同屏会另开一个房间。"},
    {"Local co-op starts its own game: stop hosting or leave this game on the Your game page.", "本机同屏要开自己的房间：请先在“你的房间”页面停止开房或离开。"},
    {"Magic", "魔力"},
    {"Malice for a hit", "命中得恶意"},
    {"Malice for a loss", "损失得恶意"},
    {"Malice spawns", "恶意召唤"},
    {"Mane and tail", "鬃毛和尾巴"},
    {"Map", "地图"},
    {"Model", "模型"},
    {"More rules", "更多规则"},
    {"Name tags", "名字标签"},
    {"Name tags, and players and their names on the map.", "名字标签，以及地图上的玩家和名字。"},
    {"Navi: Body", "娜薇：身体"},
    {"Navi: Glow", "娜薇：光晕"},
    {"Navi: Wings", "娜薇：翅膀"},
    {"No takes near a Hero", "英雄附近禁止附身"},
    {"Not hosting", "未开房"},
    {"Not in a game without a host.", "没有房主的房间里无法使用。"},
    {"Not set", "未设置"},
    {"Not shared: each player's pickups are their own. Applies at your next Host.", "不共享：每位玩家的拾取物各归各的。下次开房时生效。"},
    {"Noticed any player", "注意到任意玩家"},
    {"Off: a floor switch is held only by your own Link or a block. Applies at your next Host.", "关：地面开关只能由你自己的林克或箱子压住。下次开房时生效。"},
    {"On: a character for child Link and one for adult Link. The one you pick on the Characters page is for the age you are now; when Link grows up or goes back in time, you become the one picked for that age. The age you are in takes the character shown now on the next frame.", "开：童年和成年林克各用一个角色。在角色页面选的是当前年龄的角色；长大或回到过去时，换成为那个年龄选的角色。当前年龄下一帧就换成此刻显示的角色。"},
    {"On: get it ready here, then Start puts it in force for everyone. A Villain is a spirit no enemy sees, who takes over an enemy by touching it and fights the Heroes.", "开：在这里做好准备，再按开始对所有人生效。反派是敌人看不见的幽魂，碰到敌人即可附身，与英雄作战。"},
    {"On: the Goron and Zora tunics' hood trims take the Cap trim colour too.", "开：鼓隆和卓拉服装的兜帽镶边也使用帽饰颜色。"},
    {"On: when the connection drops, this game joins the same game again by itself.", "开：连接中断时，本游戏自动重新加入原来的房间。"},
    {"On: you let in each player who asks to join (Let in or Refuse on Your game).", "开：每位申请加入的玩家都由你放行（在“你的房间”里选放行或拒绝）。"},
    {"One monitor each", "每人一台显示器"},
    {"One monitor each (full screen or window per player). Used when you press Start or Place the windows.", "每人一台显示器（每位玩家全屏或窗口）。按“开始”或“摆放窗口”时使用。"},
    {"Only that player reads it. A number, or the start of a name.", "只有对方能看到。输入编号或名字开头。"},
    {"Only the host changes this; it shows what the host chose.", "只有房主能更改；这里显示房主的选择。"},
    {"Other players in a custom model you have installed too show as that model. Off: they show as Link. From the next start.", "装了同一自定义模型的其他玩家显示为该模型。关：显示为林克。下次启动时生效。"},
    {"Pastes the invite code or address your friend sent you and joins their game.", "粘贴朋友发来的邀请码或地址并加入对方房间。"},
    {"Picks your side when Heroes vs Villains is on. A Villain takes over enemies.", "开启英雄对反派时选择你的阵营。反派会附身敌人。"},
    {"Picture", "画面"},
    {"Players pick", "玩家自选"},
    {"Port, addresses for your network or a VPN, an answer code, the relay.", "端口、本地网络或 VPN 地址、应答码、中转。"},
    {"Press T to chat; Enter sends, Esc closes. Another key: Settings, You, Chat key.", "按 T 聊天；Enter 发送，Esc 关闭。换按键：设置、你的角色、聊天键。"},
    {"Press the left stick in to leave an enemy or hop to the next Hero. Hold it: the nearest Hero.", "按下左摇杆可离开敌人或跳到下一位英雄。长按：最近的英雄。"},
    {"Protect weak Heroes", "保护虚弱的英雄"},
    {"Proximity voice chat, the microphone and the voice mode.", "近距离语音、麦克风和语音模式。"},
    {"Puts the invite code on the clipboard. Send it in DMs only (it holds your internet address).", "把邀请码复制到剪贴板。只在私信里发送（里面含有你的网络地址）。"},
    {"Puts your Link at the nearest entrance of this place. No loading.", "把你的林克放到本区域最近的入口。无需读取画面。"},
    {"Quarters (one monitor)", "四分屏（单显示器）"},
    {"Quarters (one monitor). Used when you press Start or Place the windows.", "四分屏（单显示器）。按“开始”或“摆放窗口”时使用。"},
    {"Race mode", "竞速模式"},
    {"Race mode is on: turn it off first (in a race you host, stop hosting too). The two cannot both be on.", "竞速模式已开启：请先关闭（如果你正开着竞速房间，还要停止开房）。两者不能同时开启。"},
    {"Race mode, Heroes vs Villains and Trial of Courage.", "竞速模式、英雄对反派和勇气试炼。"},
    {"Ready to start", "可以开始"},
    {"Respawn grace", "重生保护"},
    {"Respawn time", "重生时间"},
    {"Restart to wear it", "重启后换上"},
    {"Resync", "重新同步"},
    {"Round score", "本局得分"},
    {"Rules", "规则"},
    {"Saddle", "马鞍"},
    {"Says the Heroes vs Villains round: the time left, or who won.", "报告英雄对反派的本局情况：剩余时间或胜方。"},
    {"Says the difficulty: enemies' life, their damage and how many there are.", "报告难度：敌人的生命、伤害和数量。"},
    {"Says the down-but-not-out rules: on or off, bleed-out, revive hold, hearts.", "报告倒地待救规则：开关、流血时间、救起按住时间和红心。"},
    {"Says your Malice as a Villain: how many raises you hold.", "报告你作为反派的恶意值：还能召唤几次。"},
    {"Says your side in Heroes vs Villains: Hero or Villain.", "报告你在英雄对反派中的阵营：英雄或反派。"},
    {"Sealed room", "封闭房间"},
    {"Sets the rules for the next game you host", "设置你下次开房的规则"},
    {"Shared floor switches", "共享地面开关"},
    {"Shared items", "共享道具"},
    {"Shared monitor (as before)", "共用显示器（照旧）"},
    {"Shared monitor (as before). Used when you press Start or Place the windows.", "共用显示器（照旧）。按“开始”或“摆放窗口”时使用。"},
    {"Show Villain names", "显示反派名字"},
    {"Show others' custom models", "显示他人的自定义模型"},
    {"Shrines", "神庙"},
    {"Side by side (one monitor)", "左右并排（单显示器）"},
    {"Side by side (one monitor). Used when you press Start or Place the windows.", "左右并排（单显示器）。按“开始”或“摆放窗口”时使用。"},
    {"Sides", "阵营"},
    {"Sides, rules, every player's check, and Start for everyone.", "阵营、规则、每位玩家的检查，以及为所有人开始。"},
    {"Slingshot / Bow", "弹弓 / 弓"},
    {"Sound", "声音"},
    {"Spirit look", "幽魂外观"},
    {"Start run", "开始挑战"},
    {"Start the games", "启动游戏"},
    {"Started in co-op: restart to change it.", "联机启动：重启后可改。"},
    {"Starter kit", "初始套装"},
    {"Starting raises", "初始召唤次数"},
    {"Starts a game on this PC and makes a code. Friends paste it in Join a game.", "在本机开房并生成邀请码。朋友在“加入房间”里粘贴。"},
    {"Sticks / Hammer", "树枝 / 铁锤"},
    {"Takeover warning", "附身预警"},
    {"Takeover wind-up", "附身前摇"},
    {"The cap's trims: young Link's headband and knot, adult Link's hood trims.", "帽子镶边：小林克的头带和帽结，成年林克的兜帽镶边。"},
    {"The colour of your Navi's light. The other players see it on your fairy too.", "娜薇光芒的颜色。其他玩家在你的妖精上也能看到。"},
    {"The controller, keyboard and mouse, and the chat's commands.", "手柄、键盘和鼠标，以及聊天指令。"},
    {"The games hosted on your home network.", "家里网络上开着的房间。"},
    {"The host only: easy, normal or hard for everyone. Scale on: it grows with the players.", "仅房主：为所有人设置简单、普通或困难。开启缩放时随人数增强。"},
    {"The host only: in boss fights, each earlier down makes a revive take longer.", "仅房主：Boss 战中，每多倒地一次救起耗时更久。"},
    {"The host only: lets in the player asking to join (first, or by name). Add always: no more asking.", "仅房主：放行申请加入的玩家（第一位，或按名字）。加 always：以后不再询问。"},
    {"The host only: life 25 to 500, damage 25 to 400, enemies 100 to 300 percent, in steps of 25.", "仅房主：生命 25 到 500、伤害 25 到 400、敌人数量 100 到 300（百分比），步长 25。"},
    {"The host only: on, a player out of hearts goes down and can be revived; off, they die.", "仅房主：开启后红心耗尽的玩家会倒地，可以被救起；关闭则直接阵亡。"},
    {"The host only: starts Heroes vs Villains for everyone, or stops it.", "仅房主：为所有人开始或停止英雄对反派。"},
    {"The host only: starts a round for everyone, or ends it with no winner.", "仅房主：为所有人开始一局，或无胜方地结束。"},
    {"The host only: takes that player out for good; Banned players (Lobby) lifts it.", "仅房主：永久移出该玩家；可在大厅的封禁名单里解除。"},
    {"The host only: turns away the player asking to join. Add always: bans them.", "仅房主：拒绝申请加入的玩家。加 always：直接封禁。"},
    {"The host sets this", "由房主设置"},
    {"The host starts the run.", "由房主开始挑战。"},
    {"The host's rules for this game, to read.", "本房间房主的规则，仅供查看。"},
    {"The host: nobody hears or reads them. Others: only you, and nobody is told. Add voice or chat.", "房主：没人听得到或看得到对方。其他人：只有你，且不会通知任何人。可加 voice 或 chat。"},
    {"The invite code, who is in, the join password, the rules, and Stop hosting.", "邀请码、在线玩家、加入密码、规则和停止开房。"},
    {"Who is in, the join password, the rules, and Stop hosting.", "在线玩家、加入密码、规则和停止开房。"},
    {"The picture's shape in each part of the screen. A game takes it when it starts.", "每块画面区域里的画面比例。游戏启动时应用。"},
    {"The public games on your relay: anyone can join them.", "你的中转服务器上的公开房间：任何人都能加入。"},
    {"The relay your next game uses: Settings > Hosting changes it.", "下次开房使用的中转：在“设置 > 开房”里更改。"},
    {"The rules of this game, yours to change.", "本房间的规则，由你更改。"},
    {"The server sets this", "由服务器设置"},
    {"The server sets this.", "由服务器设置。"},
    {"This game hosts a private game for this PC only, and the other games start beside it: each its own window, controller, colour and name. Each player then loads a save or presses Continue. About 10 GB of RAM a game.", "本游戏只为本机开一个私人房间，其他游戏在旁边启动：各有自己的窗口、手柄、颜色和名字。然后每位玩家读档或按“继续”。每个游戏约需 10 GB 内存。"},
    {"This game's rules, set by its server.", "本房间的规则，由服务器设定。"},
    {"This public game has no host.", "这个公开房间没有房主。"},
    {"To the nearest entrance here (in a boss fight: your boss room spot). Close the menu to go.", "传到本区域最近的入口（Boss 战中：你的 Boss 房位置）。关闭菜单后出发。"},
    {"Top and bottom", "上下分屏"},
    {"Top and bottom (one monitor). Used when you press Start or Place the windows.", "上下分屏（单显示器）。按“开始”或“摆放窗口”时使用。"},
    {"Trial of Courage", "勇气试炼"},
    {"Two to four games on this PC, one per controller. Pick how many, then Start.", "本机运行两到四个游戏，每人一个手柄。选好数量后开始。"},
    {"Type a room or address", "输入房间名或地址"},
    {"Unlimited", "无限"},
    {"Unstuck", "脱困"},
    {"Vest", "背心"},
    {"Villain lives", "反派命数"},
    {"Villain: left stick", "反派：左摇杆"},
    {"Villains", "反派"},
    {"Villains see Hero names", "反派能看到英雄名字"},
    {"Voice", "语音"},
    {"Wait after leaving", "离开后等待"},
    {"Wait between hops", "两次跳转间隔"},
    {"Waiting for the host to let you in", "正在等房主放行"},
    {"Waves of enemies in a sealed arena, with a kit you pick. Your story save is not changed.", "在封闭竞技场迎战一波波敌人，套装自选。剧情存档不会改动。"},
    {"What the players share: Gold Skulltulas, floor switches and item pickups.", "玩家之间共享的内容：金色骷髅蜘蛛和地面开关。"},
    {"What your next hosted game uses: players, room name, port, relay, password.", "下次开房使用的内容：人数、房间名、端口、中转、密码。"},
    {"Who can join, approving joins, and the join password.", "谁能加入、加入审批和加入密码。"},
    {"Who is in your game: the Lobby tab.", "房间里有谁：大厅标签页。"},
    {"Who you are as adult Link. Left and Right choose.", "成年林克时你的角色。左右键选择。"},
    {"Who you are as child Link. Left and Right choose.", "童年林克时你的角色。左右键选择。"},
    {"Whole world", "整个世界"},
    {"Wings", "翅膀"},
    {"World never pauses", "世界不暂停"},
    {"You are hosting a game. To join a friend's game instead, stop hosting first: Host, then Stop hosting.", "你正在开房。要加入朋友的房间，请先停止开房：“开房”，再选停止开房。"},
    {"You are hosting. To join a friend, stop hosting first: Your game, then Stop hosting.", "你正在开房。要加入朋友，请先停止开房：“你的房间”，再选停止开房。"},
    {"You host now; the server runs elsewhere.", "现在由你当房主。"},
    {"You host this game: who is in, the rules, Auto-rejoin, and Leave the game.", "本房间由你做主：在线玩家、规则、自动重连和离开房间。"},
    {"Your Epona's coat. The other players see it on your horse too.", "你的艾波娜的毛色。其他玩家在你的马上也能看到。"},
    {"Your Epona's eyes. The other players see them on your horse too.", "你的艾波娜的眼睛。其他玩家在你的马上也能看到。"},
    {"Your Epona's mane and tail. The other players see it on your horse too.", "你的艾波娜的鬃毛和尾巴。其他玩家在你的马上也能看到。"},
    {"Your Epona's saddle. The other players see it on your horse too.", "你的艾波娜的马鞍。其他玩家在你的马上也能看到。"},
    {"Your Link as a custom model from your coop-models folder, from the next start. Players with the same model installed see it; the others see Link.", "使用 coop-models 文件夹里的自定义模型，下次启动时生效。装了同一模型的玩家能看到；其他人看到林克。"},
    {"Your Link plays a gesture everyone sees. /here: Navi calls out too. Moving stops it.", "你的林克做一个大家都能看到的动作。/here：娜薇也会呼叫。移动即停止。"},
    {"Your Link's leather and boots. The other players see it too.", "你的林克的皮革和靴子。其他玩家也能看到。"},
    {"Your Link's sword, shield and other gear shown or hidden.", "显示或隐藏林克的剑、盾和其他装备。"},
    {"Your Link's vest. The other players see it too.", "你的林克的背心。其他玩家也能看到。"},
    {"Your Navi's body, inside her light. The other players see it on your fairy too.", "你的娜薇光芒中的身体。其他玩家在你的妖精上也能看到。"},
    {"Your Navi's wings. The other players see them on your fairy too.", "你的娜薇的翅膀。其他玩家在你的妖精上也能看到。"},
    {"Your friend's game: resync, Auto-rejoin, and Leave the game.", "朋友的房间：重新同步、自动重连和离开房间。"},
    {"Your friend's router blocks the way in: send them this answer code (it is copied already); they paste it on their Your game page (Connection).", "朋友的路由器挡住了连接：把这段应答码发给对方（已复制）；对方在“你的房间”页面（连接）粘贴。"},
    {"Your name, Link's look, a character by age and the chat key.", "你的名字、林克外观、按年龄选角色和聊天键。"},
    {"Your name, Link's look, players, voice, the chat key, controls and the map.", "你的名字、林克外观、玩家、语音、聊天键、操作和地图。"},
    {"Your public game's room name: friends find it in Join a game.", "你的公开房间名：朋友在“加入房间”里能找到。"},
    {"Tunic: Cap trim on hoods", "服装：兜帽镶边用帽饰色"},
    {"Link: Leather and boots", "林克：皮革和靴子"},
    {"Link: Vest", "林克：背心"},
    {"A ban keeps them out under any name.", "封禁后对方换任何名字都进不来。"},
    {"Ban", "封禁"},
    {"Host or join a game", "开房或加入房间"},
    {"Left and Right pick a message; A says it.", "左右键选消息；按 A 发送。"},
    {"Mute their chat", "屏蔽对方聊天"},
    {"Mute their voice", "屏蔽对方语音"},
    {"No messages yet. Say hi!", "还没有消息。打个招呼吧！"},
    {"Nobody is banned.", "没有被封禁的人。"},
    {"Not in a game yet", "尚未进入房间"},
    {"Not in a game yet. Host or Join on the Multiplayer tab.", "尚未进入房间。在“多人”标签页开房或加入。"},
    {"Pick a message", "选择一条消息"},
    {"Press to type a message for everyone in the game.", "按下后输入发给房间所有人的消息。"},
    {"Quick message", "快捷消息"},
    {"Say something", "说点什么"},
    {"Send", "发送"},
    {"Somebody asks to join your game: let them in or refuse.", "有人申请加入你的房间：放行或拒绝。"},
    {"Takes them out for good, under any name (Banned players lifts it). Asks first.", "永久移出，换任何名字都不行（封禁名单里可解除）。会先确认。"},
    {"Takes them out of the game. They can join again. Asks first.", "移出房间。对方可以重新加入。会先确认。"},
    {"The game's chat: read it, say something or send a quick message.", "房间聊天：阅读、发言或发送快捷消息。"},
    {"This is you: pick another player to mute them or go to them.", "这是你自己：选择其他玩家来屏蔽或传送过去。"},
    {"To ban a player, pick them on Players.", "请在“玩家”页选人封禁。"},
    {"Up/Down a row, Left/Right a letter, A types it. Y deletes, X capitals, + OK, B cancels.", "上下换行，左右选字母，A 输入。Y 删除，X 大写，+ 确定，B 取消。"},
    {"Who is in the game and where. Pick a player to mute, go to or (host) kick them.", "房间里有谁、在哪里。选中玩家可屏蔽、传送过去或（房主）踢出。"},
    // The Multiplayer and Lobby tabs' one-page helps (help_fit_test.cpp), and the ones coop_pause_menu.cpp joins: a kit's
    // own words, the weekly Trial's arena, and a rule with what this game has now.
    {"Who you banned: kept out of every game you host. Pick one to unban them.", "被你封禁的人：进不了你开的任何房间。选中可解除封禁。"},
    {"Starts a vote to kick them, or adds yours: they leave if most agree in 60 seconds.", "发起投票踢出他，或投上你的一票：60 秒内多数同意，他就离开。"},
    {"Every game you host starts with it on. Change it there, once you host.", "你开的每个房间默认开启。开房后在那里更改。"},
    {"For friends in the same house: copies this PC's address to paste in Join a game.", "给同一屋里的朋友：复制本机地址，让他们在“加入房间”里粘贴。"},
    {"For friends on a VPN with you (such as Radmin): copies this PC's VPN address.", "给和你连同一 VPN（如 Radmin）的朋友：复制本机的 VPN 地址。"},
    {"Heroes vs Villains never shares pickups.", "英雄对反派从不共享拾取物。"},
    {"Longer boss revives", "Boss 战救起更久"},
    {"Off: menus, talks and cutscenes stop your world. Applies at your next Host.", "关：菜单、对话和过场动画会暂停你的世界。下次开房时生效。"},
    {"Off: the world is shared, the usual co-op. Applies at your next Host.", "关：共享同一世界，即常规联机。下次开房时生效。"},
    {"On: after a ban, players new to you wait for your OK. Applies at your next Host.", "开：封禁过人之后，没和你玩过的玩家要等你同意。下次开房时生效。"},
    {"On: each time a player goes down again in a boss fight, their revive takes a quarter longer.", "开：同一玩家在 Boss 战中每再倒地一次，救起的时间就加长四分之一。"},
    {"On: every third wave a torch is lit far off. Stand by it: a small blessing for all.", "开：每三波会在远处点燃一支火把。站到旁边：所有人获得一个小祝福。"},
    {"On: fights use their changes for a group. Off: they do not. From the next fight.", "开：战斗使用为多人做的改动。关：不使用。从下一场战斗起生效。"},
    {"On: joining a game again within a day puts you where you left. Off: at the host's start.", "开：一天内再次加入同一房间，回到你离开的位置。关：从房主的起点开始。"},
    {"On: one player on a floor switch holds it for everyone. Applies at your next Host.", "开：一名玩家站在地面开关上，就为所有人压住。下次开房时生效。"},
    {"On: the world goes on in menus; enemies can hit you there. Applies at your next Host.", "开：打开菜单时世界照常运转，敌人也能打到你。下次开房时生效。"},
    {"On: you see each other, but share no world or items. Applies at your next Host.", "开：能看到彼此，但不共享世界和道具。下次开房时生效。"},
    {"Race mode never shares Gold Skulltulas.", "竞速模式从不共享金色骷髅蜘蛛。"},
    {"Race mode never shares floor switches.", "竞速模式从不共享地面开关。"},
    {"Race mode never shares item pickups.", "竞速模式从不共享拾取物。"},
    {"Saves, then loads a run file with your kit in the arena. Your story save is kept.", "先存档，再在竞技场载入带套装的挑战档。剧情存档保持不变。"},
    {"Shared: rupees, hearts, magic and ammo go to everyone. Applies at your next Host.", "共享：卢比、红心、魔力和弹药人人都有。下次开房时生效。"},
    {"The life of the enemy you Z-target, as hearts at the top. Only on your screen.", "在画面上方用红心显示你用 Z 注视的敌人的生命。仅在你的画面显示。"},
    {"The other players' names over their heads. Only on your screen.", "其他玩家头顶的名字。仅影响你的画面。"},
    {"Yours alone. Earned: each feat gives its reward. All open: every reward now.", "只对你有效。需解锁：每项成就给出它的奖励。全部开放：现在就有全部奖励。"},
    {"Your own pick. Your first sword and shield and three hearts, nothing more.", "各自选择。只有最初的剑、盾和三颗心，别无其他。"},
    {"Your own pick. Spin Burst from the start; sword hits grow with the party's level.", "各自选择。开局即可使用旋风斩爆发；剑的威力随队伍等级提升。"},
    {"Your own pick. A slingshot, a full bag and Stone Seeds; your seeds take more as the party levels up. Adult Link: a bow and Hawkeye Arrows.", "各自选择。弹弓、装满的弹袋和石头种子；种子威力随队伍等级提升。成年林克：弓和鹰眼箭。"},
    {"Your own pick. A small bomb bag, full, and Bomb Bloom; your bombs take more as the party levels up.", "各自选择。装满的小炸弹袋和炸弹花开；炸弹威力随队伍等级提升。"},
    {"Your own pick. Deku Sticks and Heartwood Stick; your stick hits take more as the party levels up. Adult Link: the hammer and Titan's Hammer.", "各自选择。德库树枝和心木棒；树枝威力随队伍等级提升。成年林克：铁锤和泰坦之锤。"},
    {"Your own pick. Full magic, Din's Fire and Din's Ember; your magic comes back by itself.", "各自选择。满格魔力、迪恩之火和迪恩余烬；魔力会自动恢复。"},
    {"Same waves for all until Monday: Sealed room. Best wave: your party size.", "到周一为止人人面对同样的敌人波次：封闭的房间。最佳波次按队伍人数计。"},
    {"Same waves for all until Monday: Hyrule Field. Best wave: your party size.", "到周一为止人人面对同样的敌人波次：海拉鲁平原。最佳波次按队伍人数计。"},
    {"Same waves for all until Monday: Ganon's Tower. Best wave: your party size.", "到周一为止人人面对同样的敌人波次：加农之塔。最佳波次按队伍人数计。"},
    {"Race mode never shares Gold Skulltulas. This game: Shared.", "竞速模式从不共享金色骷髅蜘蛛。本局：共享。"},
    {"Race mode never shares Gold Skulltulas. This game: Not shared.", "竞速模式从不共享金色骷髅蜘蛛。本局：不共享。"},
    {"Race mode never shares Gold Skulltulas. This game: Not shared (race mode).", "竞速模式从不共享金色骷髅蜘蛛。本局：不共享（竞速模式）。"},
    {"Race mode never shares floor switches. This game: On.", "竞速模式从不共享地面开关。本局：开。"},
    {"Race mode never shares floor switches. This game: Off.", "竞速模式从不共享地面开关。本局：关。"},
    {"Race mode never shares floor switches. This game: Off (race mode).", "竞速模式从不共享地面开关。本局：关（竞速模式）。"},
    {"Race mode never shares item pickups. This game: Shared.", "竞速模式从不共享拾取物。本局：共享。"},
    {"Race mode never shares item pickups. This game: Not shared.", "竞速模式从不共享拾取物。本局：不共享。"},
    {"Race mode never shares item pickups. This game: Not shared (race mode).", "竞速模式从不共享拾取物。本局：不共享（竞速模式）。"},
    {"Race mode never shares item pickups. This game: Not shared (Heroes vs Villains).", "竞速模式从不共享拾取物。本局：不共享（英雄对反派）。"},
    {"Heroes vs Villains never shares pickups. This game: Shared.", "英雄对反派从不共享拾取物。本局：共享。"},
    {"Heroes vs Villains never shares pickups. This game: Not shared.", "英雄对反派从不共享拾取物。本局：不共享。"},
    {"Heroes vs Villains never shares pickups. This game: Not shared (Heroes vs Villains).", "英雄对反派从不共享拾取物。本局：不共享（英雄对反派）。"},
    {"Yours, for the next game you host. This game: On.", "你下次开房时使用的设置。本局：开。"},
    {"Yours, for the next game you host. This game: Off.", "你下次开房时使用的设置。本局：关。"},
    {"Yours, for the next game you host. This game: Off (race mode).", "你下次开房时使用的设置。本局：关（竞速模式）。"},
    {"Yours, for the next game you host. This game: Not shared (race mode).", "你下次开房时使用的设置。本局：不共享（竞速模式）。"},
    {"Yours, for the next game you host. This game: Not shared (Heroes vs Villains).", "你下次开房时使用的设置。本局：不共享（英雄对反派）。"},
    {"Their older version cannot prove who it is, so a ban cannot be lifted for it.", "他的版本较旧，无法证明身份，所以不能为他解除封禁。"},
    {"Vote to kick", "投票踢出"},
    // The menu's note lines (coop_pause.cpp, coop_pause_menu.cpp; i18n_walk_test).
    {"Your game could not save, so you have not joined. Choose Join again: it asks to join without saving.", "你的游戏没能存档，因此没有加入。再选一次加入：会询问是否不存档加入。"},
    {"The game's autosave is off, so your game was not saved. Save in System, then Join again.", "游戏的自动存档已关闭，所以没有存档。请在系统菜单存档后再加入。"},
    {"The menu stayed open, so your game could not save. Join again and close the menu.", "菜单一直开着，游戏没能存档。请重新加入并关闭菜单。"},
    {"Your game could not save. Leave your enemy form, then Join again.", "游戏没能存档。请先解除敌人形态，再加入。"},
    {"Saving your game, then joining. Close the menu.", "正在存档，然后加入。请关闭菜单。"},
    {"Close the menu: your game saves first, then you join.", "请关闭菜单：先存档，然后加入。"},
    {"Your game saved a moment ago: you join in about {} s, keep the menu closed.", "刚刚存过档：约 {} 秒后加入，请不要打开菜单。"},
    {"Your game saved a moment ago: you join in a moment, keep the menu closed.", "刚刚存过档：马上加入，请不要打开菜单。"},
    {"No game answered at a PC called {}: trying the room {} on your relay.", "叫 {} 的电脑没有回应：正在试中转上的房间 {}。"},
    {"this is not a code (letters A-Z and 2-9 in groups of five; paste all of it)", "这不是邀请码（五个一组的字母 A-Z 和数字 2-9；请完整粘贴）"},
    {"a letter of the code is wrong or missing; copy and paste it again", "邀请码有字符错误或缺失；请重新复制粘贴"},
    {"the code does not make sense; ask for a new one", "邀请码无法识别；请让对方重新给一个"},
    {"the address in the code is not an internet address", "邀请码里的地址不是互联网地址"},
    {"this is an answer code, not an invite code: ask your friend for the code on their Host page", "这是应答码，不是邀请码：请向朋友要创建房间页上的邀请码"},
    {"the code is from a newer co-op version: close the game, start Squadala again and say yes to the update", "这个邀请码来自更新版本的联机：请关闭游戏，重开 Squadala 并同意更新"},
    {"the code is from a newer co-op version: close the game, start start-squadala.sh from a terminal and say yes to the update", "这个邀请码来自更新版本的联机：请关闭游戏，在终端运行 start-squadala.sh 并同意更新"},
    {"Co-op stopped. Back to the title screen and your own saves.", "联机已停止。回到标题画面和你自己的存档。"},
    {"Join cancelled.", "已取消加入。"},
    {"Reading this PC's networks: press this again in a moment.", "正在读取本机网络：稍后再按一次。"},
    {"There is no invite code this time, so no answer code: friends on the same network or a VPN paste your address line instead.", "这次没有邀请码，也就没有应答码：同一网络或 VPN 的朋友请粘贴你的地址行。"},
    {"The code could not be copied: no clipboard tool. Type it into your chat, or install wl-clipboard (Wayland) or xclip (X11).", "无法复制邀请码：没有剪贴板工具。请手动输入到聊天里，或安装 wl-clipboard（Wayland）或 xclip（X11）。"},
    {"Start the game from the kit to choose a model.", "请从联机套件启动游戏，才能选择模型。"},
    {"The model choice could not be saved ({}).", "模型选择没能保存（{}）。"},
    {"Applies at the next start.", "下次启动时生效。"},
    {"Asked the host for their save again.", "已再次向房主请求存档。"},
    {"Trial of Courage: close this menu to save, then the title screen.", "勇气试炼：关闭菜单存档，然后回到标题画面。"},
    {"Trial of Courage: again.", "勇气试炼：再来一次。"},
    {"Trial of Courage: back to your story file.", "勇气试炼：回到你的剧情存档。"},
    {"Trial of Courage: saving, then the title screen.", "勇气试炼：正在存档，然后回到标题画面。"},
    {"Randomizer settings: the Mods tab (R), OoT Remake Randomizer.", "随机器设置：在模组页（R）的 OoT Remake Randomizer。"},
    {"Race: close this menu, then 3, 2, 1.", "竞速：关闭菜单，然后 3、2、1 开始。"},
    {"Let them in or refuse them: the Lobby tab (L / R), Let in.", "放行或拒绝：大厅页（L / R）的“放行”。"},
    {"Who is in your game: the Lobby tab (L / R).", "房间里有谁：看大厅页（L / R）。"},
    {"That room line has no password after it. Ask the host for the join password, then type the room and the password in Join a game.", "这行房间名后面没有密码。请向房主要加入密码，然后在“加入房间”里输入房间名和密码。"},
    {"Join password: 6 to 128 characters, no spaces. It was not changed.", "加入密码：6 到 128 个字符，不能有空格。没有修改。"},
    {"Pick what it is about, or type at least 10 letters, first.", "请先选择问题类型，或至少输入 10 个字符。"},
    {"Sending...", "发送中…"},
    {"Sent (report #{}). Thank you!", "已发送（报告 #{}）。谢谢！"},
    {"Sent. Thank you!", "已发送。谢谢！"},
    {"No internet: kept on this PC, sent later.", "没有网络：已保存在本机，稍后发送。"},
    {"Kept on this PC: sent at the next start with Squadala.", "已保存在本机：下次启动 Squadala 时发送。"},
    {"A test build: kept on this PC, not sent.", "测试版本：已保存在本机，不发送。"},
    {"Too many reports from this PC: try again later.", "本机发送的报告太多：请稍后再试。"},
    {"Not sent. Please use collect-logs and /bugreport on Discord.", "没有发送。请用 collect-logs，并在 Discord 用 /bugreport。"},
    {"You just sent one: try again in {} min.", "刚发过一份：{} 分钟后再试。"},
    {"3 reports this hour: try again in {} min.", "这一小时已发 3 份：{} 分钟后再试。"},
    {"The report could not be written on this PC.", "报告没能写入本机。"},
    {"Problem report #{} sent. Thank you!", "问题报告 #{} 已发送。谢谢！"},
    {"Problem report sent. Thank you!", "问题报告已发送。谢谢！"},
    {"No internet: report kept on this PC.", "没有网络：报告保存在本机。"},
    {"Problem report kept on this PC.", "问题报告保存在本机。"},
    {"Test build: report kept on this PC.", "测试版本：报告保存在本机。"},
    {"Report not sent: try again later.", "报告没有发送：请稍后再试。"},
    {"Report not sent: use /bugreport.", "报告没有发送：请用 /bugreport。"},
    {"The report could not be written.", "报告没能写入。"},
    {"Answer code taken: connecting your friend...", "已接受应答码：正在连接朋友…"},
    {"No answer code found in what you copied: copy the whole code from your friend's message.", "复制的内容里没有应答码：请从朋友的消息里完整复制。"},
    {"A letter of that answer code is wrong or missing: ask your friend to copy and send it again.", "应答码有字符错误或缺失：请让朋友重新复制发送。"},
    {"That is an invite code, not an answer code: copy the code your friend's game shows them.", "这是邀请码，不是应答码：请复制朋友游戏里显示的码。"},
    {"Your friend's co-op is newer than yours: close the game, start Squadala again and say yes to the update.", "朋友的联机版本比你新：请关闭游戏，重开 Squadala 并同意更新。"},
    {"Your friend's co-op is newer than yours: close the game, start start-squadala.sh from a terminal and say yes to the update.", "朋友的联机版本比你新：请关闭游戏，在终端运行 start-squadala.sh 并同意更新。"},
    {"That answer code does not make sense: ask your friend for a new one.", "应答码无法识别：请让朋友重新给一个。"},
    {"That answer code was made for another invite code (an old one?): send your friend your code again.", "这个应答码对应另一个邀请码（旧的？）：请把邀请码重新发给朋友。"},
    {"That answer code is over 10 minutes old (or a PC's clock is wrong): ask your friend to join again and send the new one.", "应答码超过 10 分钟了（或某台电脑时间不对）：请让朋友重新加入并发新的。"},
    {"That answer code has no internet address: on the same network or VPN, use Same network or VPN.", "应答码里没有互联网地址：同一网络或 VPN 请用“同一网络或 VPN”。"},
};

// ---------------------------------------------------------------------------
// Traditional Chinese.

constexpr Entry kzh_Hant[] = {
    {"Multiplayer", "連線"},
    {"Host a game", "建立房間"},
    {"Join a game", "加入房間"},
    {"Local co-op", "本機雙人"},
    {"Settings", "設定"},
    {"Commands", "指令"},

    {"Hosting", "房間已開"},
    {"Starting...", "啟動中…"},
    {"Joined", "已加入"},
    {"Joining...", "加入中…"},
    {"Copy", "複製"},
    {"Paste", "貼上"},
    {"Same network or VPN", "同一網路或 VPN"},
    {"Stop hosting", "停止房間"},
    {"Start hosting", "建立房間"},
    {"Stop", "停止"},
    {"Start", "開始"},
    {"Press again to confirm", "再按一次確認"},
    {"Players", "人數"},
    {"Chat", "聊天"},
    {"Let in", "放行"},
    {"Banned players", "封鎖名單"},
    {"Villain rules", "反派規則"},
    {"Game settings", "遊戲設定"},
    {"Your player", "你的角色"},
    {"Copy your answer code", "複製你的應答碼"},
    {"Leave the game", "離開房間"},
    {"Leave", "離開"},
    {"Join", "加入"},
    {"Clear", "清除"},
    {"Open the chat", "開啟聊天"},
    {"Your name", "你的名字"},
    {"Link's look", "林克外觀"},
    {"By player number", "依玩家編號"},
    {"Players when you host", "開房人數"},
    {"Proximity voice chat", "鄰近語音"},
    {"Off", "關閉"},
    {"On", "開啟"},

    {"Open", "打開"},
    {"Type", "輸入"},
    {"Choose", "執行"},
    {"Change", "更改"},
    {"Back", "返回"},
    {"Close", "關閉"},
    {"Done", "完成"},
    {"Cancel", "取消"},

    {"You are hosting. To join a friend's game, stop yours first: Host a game, then Stop hosting.",
     "你正在開房。想加入朋友的房間，先停止自己的：建立房間 → 停止房間。"},
    {"Two players on this PC.", "同一台電腦兩人遊玩。"},
    {"The chat's commands, and the key that opens the chat.", "聊天指令，以及開啟聊天的按鍵。"},
    {"When a friend's game shows an answer code: copy the code they send, then press this.",
     "僅當朋友的遊戲顯示「應答碼」（他被路由器擋住）時：複製他傳來的碼，再按這裡。"},
    {"For friends in the same house, on your home network: copies one line with this PC's address. They paste it in Join a game instead of the code.",
     "給同屋、同一家用網路的朋友：複製含本機位址的一行，他在「加入房間」貼上這一行而不是邀請碼。"},
    {"Ends your game for everyone in it.", "結束房間，所有人都退出。"},
    {"Starts a game on this PC and makes a code for your friends.", "在本機開房並產生邀請碼。"},
    {"The most players in your game, you included.", "房間人數上限（含你自己）。"},
    {"Your friend's router blocks the way in: send them this answer code (it is copied "
     "already); they paste it on their Host page.",
     "朋友的路由器擋住了入口：把這個應答碼傳給他（已複製），他在「建立房間」頁貼上。"},
    {"Leaves your friend's game. Their game goes on without you.", "離開朋友的房間，他的房間繼續。"},
    {"Joins the last game you were in, with the same code. It works while your friend is still "
     "hosting that game.",
     "用同一邀請碼回到上次的房間（朋友仍在開房時有效）。"},
    {"Joins your friend's game.", "加入朋友的房間。"},
    {"Split screen (experimental): two games.", "分割畫面（實驗）：兩個遊戲"},
    {"1. Two kits (or Nucleus), started once.", "1. 兩個套件，各先啟動一次"},
    {"3. Host in one game, Join in the other.", "3. 一個建立房間，另一個加入"},

    {"Lists the other players, with their numbers.", "列出其他玩家及編號。"},
    {"The same as /teleport.", "同 /teleport。"},
    {"Says whether players can hurt each other (PvP) in this game.", "查看本房間是否允許玩家互相傷害（PvP）。"},
    {"The host only: lets players hurt each other, or stops it, for everyone.",
     "僅房主：為所有人開啟或關閉玩家互相傷害。"},

    {"The name the other players see: 1 to 16 characters.",
     "其他玩家看到的名字：1 到 16 個字元。"},
    {"The colour of your Link's tunic and cap. By player number: each their own.",
     "你的林克衣服和帽子的顏色（你和別人看到的）。依玩家編號：每人一個顏色。"},
    {"The most players in a game you host, you included.", "你開房時的人數上限（含你自己）。"},
    {"Talk with players near your Link; farther away is quieter. Off: no voices at all.",
     "用麥克風和靠近你的玩家說話；距離越遠聲音越小。關閉：不收也不發。"},

    {"Your name: 1 to 16 characters. It was not changed.", "名字需 1 到 16 個字元，未修改。"},
    {"Co-op is on", "連線已開啟"},
    {"Starting your game...", "正在建立房間…"},
    {"Hosting: waiting for friends", "房間已開：等待朋友加入"},
    {"In a friend's game", "已在朋友房間"},
    {"Not now.", "現在不行。"},
    {"To host or join another game, start the game again.", "要另開或加入其他房間，請重開遊戲。"},

    {"Co-op is on already in this game: stop it first, or start the game again.",
     "本局連線已經在跑了：先停止，或者重開遊戲。"},
    {"Co-op stopped. You play on alone.", "連線已停止，你獨自遊玩。"},
    {"The server is not running yet.", "伺服器還沒起來。"},
    {"Your clipboard is empty: copy your friend's answer code first, then press this again.",
     "剪貼簿是空的：請先複製朋友傳來的應答碼，再按一次這裡。"},
    {"That answer code could not be used: host again and ask your friend to join again.", "這個應答碼用不了：請重新開房，並讓朋友重新加入。"},
    {"The clipboard could not be used: write the code down instead.", "剪貼簿用不了：請把碼記下來。"},
    {"answer code taken: connecting to your friend", "已接受應答碼：正在連線朋友"},
    {"Connected!", "已連線！"},
    {"A settings file could not be written.", "有一個設定檔寫不進去。"},
    {"No co-op kit found with this game: only your name was saved (coop.ini).",
     "這個遊戲旁邊沒找到連線套件：只儲存了你的名字（coop.ini）。"},
    {"Saved. Co-op is on: some settings count the next time you host or join.",
     "已儲存。本局連線在跑：部分設定下次開房/加入時才生效。"},
    {"Saved. Your new name counts now.", "已儲存。新名字現在就生效。"},
    {"Link wears it when this menu closes.", "關閉此選單後林克就會換上。"},

    {"No {} yet.", "還沒有{}。"},
    {"Copied: {}", "已複製：{}"},
    {"Join {} again", "再次加入 {}"},
    {"Hosting: {} players", "房間中：{} 人"},
    {"Co-op is on: {} players", "連線已開啟：{} 人"},
    {"{} friend(s) joined.", "{} 位朋友已加入。"},
    {"Friends on your {} paste this line in Join (address and password):",
     "同屬{}的朋友把這一行貼到「加入房間」（位址+密碼）："},
    {"Friends on your {} paste this line in Join (no password needed):",
     "同屬{}的朋友把這一行貼到「加入房間」（不需要密碼）："},
    {"Getting {}'s save...", "正在取得 {} 的存檔…"},
    {"Loading {}'s save...", "正在載入 {} 的存檔…"},
    {"{}'s save is not here yet (it still loads by itself if it comes): Continue plays your own save, New Game starts a new one.",
     "{} 的存檔還沒到（到了仍會自動載入）：繼續遊戲用自己的存檔，新遊戲開一個新的。"},
    {"{} has no save yet: New Game starts one, Continue plays your own.",
     "{} 還沒有存檔：新遊戲開一個，繼續遊戲用自己的。"},
    {"Press Continue to play {}'s save.", "按「繼續遊戲」玩 {} 的存檔。"},
    {"invite code", "邀請碼"},
    {"answer code", "應答碼"},
    {"No Heroes vs Villains setup yet.", "還沒有英雄對反派設定。"},
    {"Multiplayer: {}", "連線：{}"},

    {"That answer code didn't work: ask your friend to copy it again.",
     "這個應答碼無效：請朋友再複製一次。"},
    {"Your code for friends is still:", "給朋友的邀請碼仍是："},
    {"That code is not right.", "這個碼不對。"},
    {"Ask your friend to copy their code again and send it to you.",
     "請朋友再複製一次他的碼傳給你。"},
    {"Another co-op window is already open on this PC.", "這台電腦上已經開著一個連線視窗。"},
    {"Close it (or restart the PC), then press Host again.",
     "關掉它（或重開電腦），再按一次「建立房間」。"},
    {"Close it (or restart the PC), then press Join again.",
     "關掉它（或重開電腦），再按一次「加入房間」。"},
    {"Co-op could not start.", "連線沒能啟動。"},
    {"Check that this PC is online, then try again. If it keeps failing, restart the game.",
     "先確認這台電腦連網，再試一次。一直失敗就重開遊戲。"},
    {"Your name is too long.", "你的名字太長。"},
    {"Not hosted: a line in coop-options.ini is wrong.", "沒有開房：coop-options.ini 裡有一行寫錯了。"},
    {"Fix server_allow or server_bind there, then Host again.", "改好其中的 server_allow 或 server_bind，然後重新開房。"},
    {"Not hosted: server_bind's address is not on this PC.", "沒有開房：server_bind 的位址不在這台電腦上。"},
    {"Start your VPN, or fix that line, then Host again.", "開啟 VPN 或改好那一行，然後重新開房。"},
    {"Not hosted: server_allow or server_bind is set.", "沒有開房：設定了 server_allow 或 server_bind。"},
    {"Host a private game, or remove those lines.", "請開私人房間，或刪掉那幾行。"},
    {"It is copied: paste it into your chat with them (Ctrl+V).",
     "已複製：貼到和朋友的聊天裡（Ctrl+V）。"},
    {"No code could be made: your internet connection blocks it.",
     "產生不了邀請碼：你的網路擋住了。"},
    {"Friends on the same home network or VPN can still join.",
     "同屋或同一 VPN 的朋友仍然能加入。"},
    {"Only this PC can join.", "只有這台電腦能加入。"},
    {"Your router may block friends: if so, turn on UPnP in its settings.",
     "路由器可能擋住朋友：可在其設定裡打開 UPnP。"},
    {"Hosting did not start.", "房間沒有開起來。"},
    {"Check that this PC is online, then press Host again.",
     "先確認這台電腦連網，再按一次「建立房間」。"},
    {"Steam friends only needs Steam: turn on Settings > Use Steam (and the Steam link next to the co-op module).",
     "「僅限 Steam 好友」需要 Steam：在設定裡開啟 Use Steam（並把 Steam link 放在連線模組旁邊）。"},
    {"Steam friends only needs the Steam link.", "「僅限 Steam 好友」需要 Steam link。"},
    {"Steam: the Steam link ended.", "Steam：Steam link 已結束執行。"},
    {"Your friend's router blocks the way in.", "朋友的路由器擋住了入口。"},
    {"Send your friend this answer code; they press \"Paste answer code\" on their Host page:",
     "把這個應答碼傳給朋友，讓他在「建立房間」頁按「貼上應答碼」："},
    // Row 209: still no way in after the helper's wait
    {"Or ask them to turn on UPnP in their router's settings and host again.",
     "或者請他打開路由器的 UPnP 再開一次房。"},
    {"Connected! Choose your file and play.", "已連線！選擇存檔開始玩。"},
    {"Your friend could not be reached.", "聯絡不上你的朋友。"},
    {"Check that they are hosting right now and that the code is their newest one.",
     "確認他此刻正在開房，而且這個碼是他最新的。"},

    {"No home-network or VPN address was found on this PC.",
     "這台電腦上沒找到內網或 VPN 位址。"},
    {"On a VPN? Start your VPN program (Radmin VPN, Hamachi), then press this again.",
     "在用 VPN？先啟動 VPN 程式（Radmin VPN、Hamachi），再按一次這裡。"},
    {"Type it into your chat with them, exactly as it is.",
     "原樣打進和朋友的聊天裡。"},
    {"If that does not work, try another of this PC's addresses in its place:", "如果不行，換用本機的另一個位址："},
    {"If Windows asks about the firewall, allow the game on private networks.",
     "如果 Windows 問防火牆，允許遊戲在專用網路上通行。"},
    {"home network", "內網"},

    {"Paste or type the invite code your host sent you first.",
     "請先貼上或輸入房主傳來的邀請碼。"},
    {"That invite code is not right; ask the host to copy it again.",
     "這個邀請碼不對：請房主再複製一次。"},
    {"The join password after the address: no spaces, at most 128 characters.",
     "位址後面的加入密碼：不能有空格，最多 128 個字元。"},
    {"That is not an invite code or a server address.", "這不是邀請碼，也不是伺服器位址。"},
    {"hosting", "開房中"},
    {"joining", "加入中"},
    {"joined", "已加入"},

    {"Say something (Enter sends, Esc closes)", "說點什麼（Enter 傳送，Esc 關閉）"},
    {"Player", "玩家"},
    {"State", "狀態"},
    {"Ping", "延遲"},
    {"Place", "地點"},
    {"Scene", "場景"},
    {" (you)", "（你）"},
    {" (host)", "（房主）"},
    {"Player list", "玩家列表"},
    {"?", "?"},

    {"Co-op item cheats (debug): a click or Enter gives, F8 or Esc closes",
     "連線物品作弊（除錯）：點擊或 Enter 給予，F8 或 Esc 關閉"},
    {"Find: ", "尋找："},
    {"Quick gifts (type to find any item flag):", "快捷禮物（輸入可尋找任意物品標記）："},
    {"Item flags with that in the name:", "名字裡含該字串的物品標記："},
    {"(none)", "（無）"},
    {"Gold Skulltula token (+1)", "金骷髏徽章（+1）"},
    {"Heart piece (+1, count only, no heart shown)", "心之碎片（+1，只計數，不顯示心）"},
    {"Heart container (+1 heart)", "心之容器（+1 顆心）"},
    {"Small key, Forest Temple (+1)", "小鑰匙，森之神殿（+1）"},
    {"Hookshot", "鉤索"},
    {"Song of Storms", "暴風之歌"},

    // ---- 0.11: the rows and lines added since (pr224 merge) -------------
    {"Same network", "同一網路"},
    {"For friends on a VPN with you (Radmin VPN, Hamachi, ZeroTier, Tailscale, WireGuard): copies one line with this PC's VPN address. They paste it in Join a game instead of the code.",
     "給同一 VPN 的朋友：複製含你 VPN 位址的一行，他在「加入房間」貼上它（不是邀請碼）。"},
    {"Customize Link", "自訂林克"},
    {"Chat key", "聊天鍵"},
    {"The key that opens the chat box in the game. Off: no chat box.", "遊戲中打開聊天框的鍵。關閉：沒有聊天框。"},
    {"Chat background", "聊天背景"},
    {"On: a dark band behind the chat text, easier to read on snow. Only on your screen.", "開啟：聊天文字後有深色底，在雪地上更易讀。只在你的螢幕上。"},
    {"Controller", "手把"},
    {"Which controller this game reads: all (window in front), one (any time) or none.",
     "本遊戲讀取哪個手把：全部（視窗在前景時）、其中一個（背景也讀），或不讀。"},
    {"Keyboard and mouse", "鍵盤和滑鼠"},
    {"Keyboard and mouse: only with this window in front, also in background, or off.",
     "視窗在前景：僅本遊戲在前景時鍵鼠有效。背景也有效：其他視窗後面按鍵也算。關閉：都不用。"},
    {"Show players on map", "在地圖上顯示玩家"},
    {"Arrows for the other players on the minimap and the Map page, not the world map.",
     "其他玩家以自己顏色的箭頭顯示在小地圖和地圖頁上（世界地圖不顯示）。關閉：不顯示。"},
    {"Names on map", "地圖上的名字"},
    {"Each player's name beside their arrow on the maps. Off: the arrows only.", "地圖上每個箭頭旁顯示玩家名字。關閉：只顯示箭頭。"},
    {"Party health", "隊友血量"},
    {"Hearts", "紅心"},
    {"Bar", "血條"},
    {"The other players' health at the left of the screen: rows of hearts, or a small bar each.", "畫面左側其他玩家的血量顯示方式：多排紅心，或每人一條小血條。你自己的紅心不變。"},
    {"No home-network address was found on this PC.", "這台電腦上沒找到家用網路位址。"},
    {"No VPN found.", "沒找到 VPN。"},
    {"Using one (Radmin VPN, Hamachi, ZeroTier, Tailscale, WireGuard)? Start it, then press this again.",
     "在用 VPN（Radmin VPN、Hamachi、ZeroTier、Tailscale、WireGuard）？先啟動它，再按一次這裡。"},
    {"Host a game first: a friend's answer code is pasted while you host.", "請先開房：朋友的應答碼要在開房時貼上。"},
    {"No co-op kit found with this game: the choice counts until the game closes.", "這個遊戲旁邊沒找到連線套件：這個選擇到遊戲關閉前有效。"},
    {"A settings file could not be written: the choice counts until the game closes.", "有一個設定檔寫不進去：這個選擇到遊戲關閉前有效。"},
    {"The clipboard could not be read (another program had it open): press this again.", "剪貼簿讀不了（被別的程式占用）：再按一次這裡。"},
    {"That is your own invite code: copy the answer code your friend sends back to you.", "這是你自己的邀請碼：要複製的是朋友回傳給你的那個。"},
    {"Getting {}'s save: it loads by itself when it is here...", "正在取得 {} 的存檔：到了會自動載入…"},
    {"{}'s game ended before the save came: Continue plays your own save, New Game starts a new one.",
     "{} 的遊戲在存檔送到前結束了：繼續遊戲用自己的存檔，新遊戲開一個新的。"},
    {"Host save loading, don't load a save.", "房主存檔載入中，先別載入存檔。"},
    {"Success, load any save.", "成功，載入任意存檔。"},
    {"Success, load any save for changes to occur.", "成功，載入任意存檔以生效。"},
    {"You joined with a file loaded: the host's save is coming. To play from the host's progress, go back to the "
     "title and load a save once the chat says Success.",
     "你在已載入存檔時加入：房主的存檔正在傳來。要從房主的進度遊玩，請回到標題畫面，等聊天欄顯示「成功」後再載入存檔。"},
    {"That save loaded before the host's save was in: go back to the title and load a save after Success.",
     "這個存檔在房主存檔送到前就載入了：回到標題畫面，等「成功」後再載入存檔。"},
    {"The host's save did not come: play on, or join again to get it.", "房主的存檔沒有送到：繼續玩，或重新加入來取得。"},
    {"The host has no save yet: New Game starts one, Continue plays your own.", "房主還沒有存檔：新遊戲開一個，繼續遊戲用自己的。"},
    {"Getting {}'s save: don't load a save yet...", "正在取得 {} 的存檔：先別載入存檔…"},
    {"{}'s save is in: load any save.", "{} 的存檔已到：載入任意存檔。"},
    {"{}'s save is not here yet (the chat says Success when it is): Continue plays your own save, New Game starts a new one.",
     "{} 的存檔還沒到（到了聊天會顯示「成功」）：繼續遊戲用自己的存檔，新遊戲開一個新的。"},

    // ---- The Lobby and Mods tabs (0.11) --------------------------------
    {"Lobby", "大廳"},
    {"Mods", "模組"},
    {"Once this game is in the session,", "這局進了遊戲後，"},
    {"the players show here.", "玩家會顯示在這裡。"},
    {"Load your file to play:", "載入存檔才能玩："},
    {"the others see you once you do.", "載入之後其他玩家才看得到你。"},
    {"Co-op is starting...", "連線正在啟動…"},
    // Row 208: the Lobby tab while this game is not in the session yet
    {"The host has to let you in.", "房主需要讓你進入。"},
    {"They answer with /allow in their chat. This page joins by itself once they do.", "房主在聊天裡輸入 /allow 回應。回應後這裡會自動加入。"},
    // (design-host-approval-unanswered P2: the held join's clock, m:ss)
    {"The host has not answered yet ({}).", "房主還沒有回應（{}）。"},
    {"They may be in a cutscene. Message them, or keep this page open: you get in when they answer.", "房主可能正在過場中。傳訊息給房主，或保持此頁開啟：房主回應後你就會進入。"},
    {"The host's game has not answered yet.", "房主的遊戲還沒有回應。"},
    {"Ask the host to choose Host (Multiplayer tab, or the title screen). Keep this page open: it joins by itself.", "請房主選擇「建立房間」（「連線」頁或標題畫面）。保持此頁開啟：會自動加入。"},
    {"Ask the host to choose Host (Multiplayer tab, or the title screen). If they host already, send them this answer code: {}", "請房主選「建立房間」（連線頁或標題）。已建的話，把這個應答碼發給他：{}"},
    {"Joining the host's game...", "正在加入房主的遊戲…"},
    {"Looking for the host's game...", "正在尋找房主的遊戲…"},
    {"Invite", "邀請"},
    
    {"Only the host has the code: ask for it.", "只有房主有邀請碼：向他要。"},
    {"Host", "房主"},
    {"You stop hearing them. Only in your game: nobody is told.", "你不再聽到他說話。只在你這邊生效，不會通知任何人。"},
    {"Their chat lines stop showing in your game. Nobody is told.", "他的聊天不再顯示在你的遊戲裡。不會通知任何人。"},
    {"Teleport to them", "傳送到他身邊"},
    {"Your Link goes to where they stand, as /teleport does (they must not be busy or in a boss fight).",
     "你的林克傳送到他站的位置，效果同 /teleport（他不能正在忙碌或打 BOSS）。"},
    {"This is you. Pick another player to mute them or go to them.", "這是你自己。選擇其他玩家可以屏蔽他或傳送到他那裡。"},
    {"The server stops passing their voice on to anyone.", "伺服器不再把他的語音轉發給任何人。"},
    {"The server drops their chat lines.", "伺服器會丟棄他的聊天訊息。"},
    {"Kick", "踢出"},
    {"Takes them out of the game. They can join again.", "把他踢出遊戲，他還能再加入。"},
    {"Resync from host", "從房主重新同步"},
    {"Gets the host's save again. Back on the title, it is switched to once the chat says Success; while you play nothing changes until then. Your own saves are never touched.", "重新取房主的存檔：回標題，聊天顯示 Success 後載入即可；你的檔不變。"},
    {"Asked the host for its save: the chat says how it goes.", "已向房主要存檔：進展見聊天。"},
    {"downed", "倒地"},
    {"out", "出局"},
    {"fainted", "力盡"},
    {"talking", "說話中"},
    {"muted", "已靜音"},
    {"voice", "語音"},
    {"chat", "聊天"},
    {"voice and chat", "語音和聊天"},
    {"Off / On", "關 / 開"},
    {"red", "紅色"},
    {"orange", "橙色"},
    {"yellow", "黃色"},
    {"green", "綠色"},
    {"cyan", "青色"},
    {"blue", "藍色"},
    {"purple", "紫色"},
    {"pink", "粉色"},
    {"white", "白色"},
    {"black", "黑色"},
    {"brown", "棕色"},
    {"gray", "灰色"},
    {"grey", "灰色"},
    {"This mod is gone from the folder.", "這個模組已從資料夾裡消失。"},
    {"Randomizer", "隨機模式"},
    {"Off: the game leaves this mod out from its next start.", "關閉：遊戲下次啟動時不會載入這個模組。"},
    {"(empty)", "（空）"},
    {"In this co-op game the host sets this.", "連線時由房主設定。"},
    {"Counts after a restart.", "重新啟動後生效。"},
    {"Type or Ctrl+V, then Enter. Esc: as it was.", "輸入或按 Ctrl+V，然後按 Enter。Esc：保持原樣。"},
    {"{} characters ({} of {} bytes)", "{} 個字符（{} / {} 字節）"},
    {"Reset the game to use the changes.", "重新啟動遊戲以套用變更。"},
    {"Switch", "切換"},
    {"Co-op: waiting for the host's list of mods.", "連線：正在等待房主的模組清單。"},
    {"Co-op: your mods match the host's.", "連線：你的模組與房主一致。"},
    {"Host: {}", "房主：{}"},
    {"Host: {} (you)", "房主：{}（你）"},
    {"{} (you)", "{}（你）"},
    {"Players: {}", "玩家：{}"},
    {"Player {}", "玩家 {}"},
    {", the host", "，房主"},
    {"{} hearts", "{} 顆心"},
    {"{} ms", "{} 毫秒"},
    {"{} / {} hearts", "{} / {} 顆心"},
    {"{} more player can join", "還能進 {} 人"},
    {"{} more players can join", "還能進 {} 人"},
    {"The host muted their {} for everyone.", "房主對所有人屏蔽了他的{}。"},
    {"Teleporting to {}: the chat says how it goes.", "正在傳送到 {}：過程會顯示在聊天裡。"},
    {"Kicking {}.", "正在踢出 {}。"},
    {"Banning {}.", "正在封禁 {}。"},
    {"Restart needed: {}", "需要重新啟動：{}"},
    {"No mods in {}. Put each mod in its own folder there.", "{} 裡沒有模組。每個模組放一個自己的資料夾。"},
    {"Randomizer: {}", "隨機模式：{}"},
    {"Co-op: {}", "連線：{}"},
    {"Player {} (you)", "玩家 {}（你）"},
    {"Player {}. Press to see what you can do.", "玩家 {}。按這裡查看能做什麼。"},
    {"Player {}. Press to see yourself.", "玩家 {}。按這裡查看自己的情況。"},
    {"Voice mode", "語音模式"},
    {"Open mic: heard when you speak. Push to talk: only while you hold {}. Best on speakers.",
     "自由麥：說話即被聽到（靜音和輕聲不發送）。按鍵說話：按住 {} 才發送；用喇叭時建議開。"},
    {"When a friend's game shows an answer code: copy the code they send, then press this.",
     "僅當朋友的遊戲顯示「應答碼」（他被路由器擋住）時：複製他傳來的碼，再按這裡。"},
    {"Your friend's router blocks the way in: send them this answer code (it is copied already); they paste it on their Host page.",
     "朋友的遊戲被路由器擋住了：把這個應答碼發給他（已複製），他貼到自己的「建立房間」頁。"},
    {"Joins the last game you were in, with the same code. It works while your friend is still hosting that game.",
     "用同一邀請碼回到上次的房間（朋友仍在開房時有效）。"},
    {"The colour of your Link's tunic and cap. By player number: each their own.",
     "你的林克束衣和帽子的顏色，你自己和其他玩家看到的樣子。按玩家編號：每人用自己的顏色。"},
    {"Talk with players near your Link; farther away is quieter. Off: no voices at all.",
     "用麥克風與林克附近的玩家說話；離得越遠聲音越小。關閉：不傳送也不接收語音。"},
    {"Push to talk", "按鍵說話"},
    // (the start screen's ask for a /bugreport after a crash, coop_problem_ask.h kWords: 40 bytes each at most)
    {"The game crashed last time.", "遊戲上次當機了。"},
    {"Loading got stuck last time.", "上次載入卡住了。"},
    {"Please send /bugreport on Discord", "請在 Discord 傳送 /bugreport"},
    {"with the zip of collect-logs.cmd.", "附上 collect-logs.cmd 的壓縮檔。"},
    {"OK", "確定"},
    // (a character not downloaded, Snail's Character Select: coop_char_slots.h MissingLine)
    {"This character is not downloaded: press N at the kit's start to get Snail's NPC characters.", "這個角色還沒下載：在套件啟動時按 N，即可取得 Snail 的 NPC 角色。"},
    {"A player", "一名玩家"},
    {"{} plays a character you have not downloaded, shown as Link (press N at the kit's start to get Snail's NPC characters).", "{} 用的角色你還沒下載，顯示為林克（在套件啟動時按 N，即可取得 Snail 的 NPC 角色）。"},
    {"Player {} plays a character you have not downloaded, shown as Link (press N at the kit's start to get Snail's NPC characters).", "玩家 {} 用的角色你還沒下載，顯示為林克（在套件啟動時按 N，即可取得 Snail 的 NPC 角色）。"},
    {"Open mic", "自由麥"},
    {"The host only: takes that player out of the game. They can join again.", "僅房主：把該玩家踢出遊戲。他還能再加入。"},
    {"Undoes /mute (add voice or chat for only that).", "撤銷 /mute（只對語音或聊天就加 voice 或 chat）。"},
    
    
    {"VPN", "VPN"},
    {"Your friend's router blocks the way in: send them this answer code (it is copied already); they paste it on their Host page.",
     "朋友的遊戲被路由器擋住了：把這個應答碼發給他（已複製），他貼到自己的「建立房間」頁。"},
    
    {"Elite", "精英"},
    {"You", "你"},
    {"You are down", "你倒下了"},
    {"is reviving you", "正在救你"},
    {"Reviving", "正在救"},
    {"Hold B to revive", "按住 B 施救"},
    {"Watching", "正在觀看"},
    {"You gave up", "你放棄了"},
    {"Time ran out", "時間到了"},
    {"The fight is on", "頭目戰仍在繼續"},
    {"back when no enemy is near", "附近沒有敵人時回來"},
    {"back when the boss falls", "頭目倒下後回來"},
    {"back at the next wave", "下一波開始時回來"},
    {"no respawns left", "沒有剩餘的復活次數"},
    {"A: next player", "A：下一位玩家"},
    {"(out of sight)", "（不在視野內）"},
    {"all", "全部"},
    {"none (keyboard + mouse)", "不讀（鍵盤和滑鼠）"},
    {" (not connected)", "（未連接）"},
    {"window in front", "視窗在前景"},
    {"also in background", "背景也有效"},
    {"off", "關閉"},
    {"Tunic", "束衣"},
    {"Kokiri Tunic", "科奇里束衣"},
    {"Goron Tunic", "哥隆束衣"},
    {"Zora Tunic", "佐拉束衣"},
    {"Hylian Shield", "海利亞盾"},
    {"Mirror Shield", "鏡盾"},
    {"Deku Shield", "德庫盾"},
    {"Kokiri Sword", "科奇里劍"},
    {"Master Sword", "大師之劍"},
    {"Biggoron's Sword", "大古隆之劍"},
    {"Boots", "靴子"},
    {"Gauntlets", "護手"},
    {"Frame", "外框"},
    {"Face", "面"},
    {"Emblem", "紋章"},
    {"Rim", "邊"},
    {"Mirror", "鏡面"},
    {"Wood", "木"},
    {"Blade", "劍身"},
    {"Hilt", "劍柄"},
    {"Leather", "皮革"},
    {"Metal", "金屬"},
    {"The tunic and the cap (one piece on adult Link).", "束衣和帽子（成年林克是連體的）。"},
    {"The red cloth; the gold trim and the plates stay.", "紅色布料；金色滾邊和甲片不變。"},
    {"The blue cloth and the scale pattern.", "藍色布料和鱗片花紋。"},
    {"The metal rim, and the cross on the back.", "金屬外框，以及背面的十字。"},
    {"The blue face.", "藍色的盾面。"},
    {"The red bird; the gold Triforce stays.", "紅色鳥紋；金色三角不變。"},
    {"The red rim.", "紅色邊。"},
    {"The mirror.", "鏡面。"},
    {"The whole shield: it is one piece of wood.", "整個盾：它是一整塊木頭。"},
    {"The blade only: the grip is the Hilt below.", "僅劍身：握柄是下面的劍柄。"},
    {"The blade only: the grip and wings are the Hilt below; the gold stays.", "僅劍身：握柄和翼是下面的劍柄；金色部分不變。"},
    {"The leather grip.", "皮革握柄。"},
    {"The blue grip and wings; the gold and the gem stay.", "藍色握柄和翼；金色部分與寶石不變。"},
    {"The blue grip.", "藍色握柄。"},
    {"The leather of every pair: the Kokiri, Hover and Iron Boots (young Link's belts too).",
     "每一雙的皮革：科奇里靴、浮空靴和鐵靴（幼年林克的腰帶也是）。"},
    {"The metal of the Silver and the Golden Gauntlets.", "銀色護手和金色護手的金屬部分。"},
    {"Cap trim", "帽子飾邊"},
    {"Same as tunic", "同束衣"},
    {"All parts as in the game", "全部恢復遊戲自帶"},
    {"Default colour", "遊戲自帶的顏色"},
    {"This part back to the game's own colour.", "把這個部位恢復成遊戲自帶的顏色。"},
    {"Back to the list of parts.", "回到部位列表。"},
    {"Preset", "預設"},
    {"Left and Right: the preset colours.", "左右：預設顏色。"},
    {"Mixed", "自訂"},
    {"Colour", "顏色"},
    {"Mix", "調色"},
    {"Red", "紅"},
    {"Green", "綠"},
    {"Blue", "藍"},
    
    {"OoT Remake Randomizer", "OoT Remake 隨機模式"},
    {"Seed", "種子"},
    {"Game folder", "遊戲資料夾"},
    {"OOTRR program", "OOTRR 程式"},
    {"On: the game plays a randomized seed (start a new save for it).", "開啟：遊戲按隨機種子執行（需要開一個新存檔）。"},
    {"Letters and digits. Empty: a new one is made. In co-op the host's seed is everyone's.",
     "字母和數字。留空：自動產生。連線時所有人用房主的種子。"},
    
    {"Only for other game files (1.1.1, with Pack, Banc, Event and System). Empty: the kit's own (romfs beside the game).",
     "只在用別的遊戲檔案時填（1.1.1，含 Pack、Banc、Event、System）。留空用套件自帶的。"},
    {"Only for another OOTRR. Empty: the one the kit brings (tools\\ootrr beside the game).",
     "只在用別的 OOTRR 時填。留空：用工具包自帶的（遊戲旁邊的 tools\\ootrr）。"},
    {"Shuffles chests, dungeon items and rewards (OOTRR). In co-op everyone plays the host's seed and every pickup is shared. A new seed needs a restart of the game, never a game build.",
     "打亂寶箱、迷宮道具和獎勵（OOTRR）。連線共用房主的種子，拾取共享；換種子重啟即可。"},
    
    {"Enemy forms", "敵人形態"},
    {"the co-op mod", "連線模組"},
    {"Its own On setting is its switch.", "請用它自己的開關。"},
    {"Experimental. Play as the enemies you beat: hold the left stick in (keyboard: Ctrl) to pick one. Off by default. In co-op the host's switch is everyone's.",
     "實驗性。扮演你打敗過的敵人：按住左搖桿（鍵盤：Ctrl）選一個。預設關閉。連線時以房主的開關為準。"},
    {"Experimental. On: hold the left stick in to turn into an enemy you have beaten. In co-op the host's switch is everyone's.",
     "實驗性。開啟：按住左搖桿變成你打敗過的敵人。連線時以房主的開關為準。"},
    {"By {}", "作者：{}"},
    {", version {}", "，版本 {}"},
    {"The order of the mods changed: it counts from the next start.", "模組順序已改變：下次啟動生效。"},
    {"changes at the next start.", "將在下次啟動生效。"},
    
    {"below", "下層"},
    {"above", "上層"},
    {"By", "作者"},
    {", version", "，版本"},
    {"Push to talk: only while you hold", "按鍵說話：只有按住"},
    {"Best on speakers.", "用喇叭時建議開，可防回音。"},
    {". Press to see ", "。按這裡查看"},
    {"yourself.", "自己的情況。"},
    {"what you can do.", "能做些什麼。"},
    {"Open mic: heard when you speak.", "自由麥：說話即被聽到。"},
    {", ", "，"},
    {"Host: ", "房主："},
    {"Default", "預設"},
    {"Easy", "簡單"},
    {"Open world", "開放世界"},
    {"Keysanity", "鑰匙亂序"},
    {"Full shuffle", "完全亂序"},
    {"IP address", "IP 位址"},
    {"Port", "連接埠"},
    {"Port when you host", "建房連接埠"},
    {"The UDP port others reach you on (1 to 65535). A change restarts hosting.",
     "其他玩家連你的 UDP 連接埠（預設 27510），1 到 65535。開房中改動會重建房間。"},
    {"The host's UDP port (default 27510). Type a number from 1 to 65535.",
     "房主的 UDP 連接埠（預設 27510）。輸入 1 到 65535 之間的數字。"},
    {"The UDP port your game listens on when you host: 1 to 65535 (default 27510).",
     "你建房時遊戲監聽的 UDP 連接埠（預設 27510）。輸入 1 到 65535 之間的數字。"},
    {"IP address: enter a valid IP address or host name (with optional :port). It was not changed.",
     "IP 位址：請輸入有效的 IP 位址或主機名稱（可附帶 :連接埠），未修改。"},
    {"Port: enter a number from 1 to 65535. It was not changed.",
     "連接埠：請輸入 1 到 65535 之間的數字，未修改。"},
    {"Password", "密碼"},
    {"Password: no spaces, at most 128 characters. It was not changed.",
     "密碼：不能有空格，最多 128 個字元，未修改。"},
    // The boss room's chat notices (lichii/hook/coop_boss.cpp, #50): "<name> took the blue warp".
    {"{} took the blue warp", "{} 進入了藍色傳送光"},
    {"{} left the boss room", "{} 離開了 Boss 房間"},
    // ---- Ours, on top of the co-op release before this one (the tabs, the chat's notices, the
    //      pickup notices, the item and place names) ----
    {"connection lost, reconnecting", "連線斷了，正在重連"},
    {"connection too slow for the game's traffic, reconnecting", "連線太慢，跟不上遊戲的資料，正在重連"},
    {"the host muted your chat: nobody sees it", "房主封鎖了你的聊天：現在沒人看得到"},
    {"you host now: the Lobby's host controls are yours", "你現在是房主：「大廳」頁的房主操作歸你了"},
    {"Difficulty: could not be sent", "難度：沒能發出去"},
    {"teleport: wait until your game is loaded", "傳送：等你的遊戲載入好"},
    {"teleport: not during a cutscene or a talk", "傳送：過場或對話時不行"},
    {"teleport: not during your boss fight", "傳送：打 Boss 的時候不行"},
    {"teleport: stopped: your game got busy (a load, a cutscene or a fight)", "傳送：已停下：你的遊戲忙起來了（載入、過場或戰鬥）"},
    {"teleport: talk to someone or read a sign within a minute to go there", "傳送：一分鐘內和某人說話或讀一個告示，就能過去"},
    {"teleport: the game did not change scene in time; stopped", "傳送：遊戲沒能及時換場景，已停下"},
    {"teleport: stopped: the new scene did not settle", "傳送：已停下：新場景沒穩定下來"},
    {"teleport: off in this game (LICHII_COOP_TELEPORT=0)", "傳送：本局關掉了（LICHII_COOP_TELEPORT=0）"},
    {"teleport: could not ask (not connected?)", "傳送：問不到對方（沒連上？）"},
    {"teleport: stopped: the connection was lost", "傳送：已停下：連線斷了"},
    {"lobby: not connected", "大廳：沒連上"},
    {"lobby: could not be sent", "大廳：沒能發出去"},
    {"Mods: yours now match the host's", "模組：你的和房主一致了"},
    {"child", "少年"},
    {"adult", "成年"},
    {"Normal", "普通"},
    {"Hard", "困難"},
    {"Custom", "自訂"},
    {" (not scaled)", "（不隨人數）"},
    {"joined as player {}", "已加入：玩家 {}"},
    {"reconnected as player {}", "已重新連上：玩家 {}"},
    {"{} joined", "{} 加入了"},
    {"{} left", "{} 離開了"},
    {"that name is in use here or not allowed: you are still {}", "這個名稱這裡有人在用，或者不允許：你還叫 {}"},
    {"you are now called {}", "你現在叫 {}"},
    {"{} is now called {}", "{} 現在叫 {}"},
    {"server {}", "伺服器：{}"},
    {"and {} more", "還有 {} 個"},
    {"teleport: next to {}", "傳送：已經到 {} 身邊"},
    {"teleport: asking {} where they are", "傳送：在問 {} 在哪裡"},
    {"teleport: {} is coming to you", "傳送：{} 正在過來"},
    {"teleport: stopped: you left {}", "傳送：已停下：你離開了 {}"},
    {"teleport: stopped: {} left", "傳送：已停下：{} 離開了"},
    {"Difficulty: {} ({} players): life {}%, damage {}%, enemies {}%; bosses: life {}%, damage {}%", "難度 {}（{}人）生命{}% 傷害{}% 敵人{}% · Boss生命{}% 傷害{}%"},
    {"Difficulty: {} ({} player): life {}%, damage {}%, enemies {}%; bosses: life {}%, damage {}%", "難度 {}（{}人）生命{}% 傷害{}% 敵人{}% · Boss生命{}% 傷害{}%"},
    {"Enemy life {}%, damage {}%, number {}%. Boss life {}%, damage {}%.", "敵人生命{}%，傷害{}%，數量{}%。Boss生命{}%，傷害{}%。"},
    {"Difficulty: {}, {} players: life {}%, damage {}%, enemies {}%", "難度 {}（{}人）生命{}% 傷害{}% 敵人{}%"},
    {"Difficulty: {}, {} player: life {}%, damage {}%, enemies {}%", "難度 {}（{}人）生命{}% 傷害{}% 敵人{}%"},
    {"Bosses: life {}%, damage {}%", "Boss：生命{}% 傷害{}%"},
    {"Difficulty: {}: life {}%, damage {}%, enemies {}%", "難度 {}：生命{}% 傷害{}% 敵人{}%"},
    {"teleport: going to {} in {}", "傳送：去 {} 所在的 {}"},
    {"teleport: {} has gone on to {}; you are where they were. Type /teleport again to follow", "傳送：{} 已經去了 {}；你到了他剛才的位置。再輸入一次 /teleport 就能跟過去"},
    {"teleport: {} is in {}, a place for {} Link; yours is {}", "傳送：{} 在 {}，那是{}林克去的地方；你這邊是{}"},
    {"teleport: {} is in {} now: not moved there", "傳送：{} 現在在 {}：沒有過去"},
    {"teleport: {} is {} Link and you are {}: no teleport to another age's Link", "傳送：{} 是{}林克，你是{}：不能傳送到另一個時代的林克那裡"},
    {"teleport: {} is busy now; you are where they were", "傳送：{} 現在正忙；你到了他剛才的位置"},
    {"teleport: no answer from {}; you are where they were", "傳送：{} 沒回應；你到了他剛才的位置"},
    {"teleport: no answer from {} (an older build, or their game is busy)", "傳送：{} 沒回應（他的版本較舊，或者遊戲正忙）"},
    {"teleport: {} is in a dungeon: you may need its items to get on from there", "傳送：{} 在迷宮裡：要從那裡繼續，可能需要裡面的道具"},
    {"teleport: {} is in {}, a place /teleport cannot load (no start point known there)", "傳送：{} 在 {}，那個地方 /teleport 載入不了（不知道起點）"},
    {"{}: not connected", "{}：沒連上"},
    {"{}: only the host can do that", "{}：只有房主能做"},
    {"Only the host can start Heroes vs Villains.", "只有房主能開始英雄對反派。"},
    {"Only the host can stop Heroes vs Villains.", "只有房主能停止英雄對反派。"},
    {"Only the host starts it.", "只有房主能開始。"},
    {"Only the host starts it. {}", "只有房主能開始。{}"},
    {"Hunt", "獵殺"},
    {"All players ready", "所有玩家已就緒"},
    {"Alone", "只有你"},
    {"And more", "還有更多"},
    {"Checking every player...", "正在檢查所有玩家…"},
    {"Copies the \"hv setup:\" line every log got on Start: paste it with a report.", "複製開始時寫進每份日誌的設定行：回報問題時貼上。"},
    {"Copies the setup as one \"hv setup:\" line (ready to start): paste it with a report.", "把目前設定複製成一行（等待開始）：回報問題時貼上。"},
    {"Each player picks their own side.", "每名玩家自己選陣營。"},
    {"Every check passed: Start is open.", "檢查全部通過：可以開始了。"},
    {"Fix the lines above first.", "請先解決上面各項。"},
    {"Host assigns", "房主分配"},
    {"Not ready", "未就緒"},
    {"Once you host, every player's pack, mods and co-op release are checked here.", "開房後，這裡會檢查每名玩家的角色包、模組和連線版本。"},
    {"Players join once you host; each starts a Hero.", "開房後玩家才能加入；每人起初都是英雄。"},
    {"Players pick: each player picks Hero or Villain. Host assigns: the host sets every side on the rows below, past the Villains number too.", "玩家自選：各人選英雄或反派。房主分配：房主在下面各行設定每個人的陣營，可超過反派人數。"},
    {"Ready", "就緒"},
    {"Ready.", "就緒。"},
    {"Running", "進行中"},
    {"Running: Stop it first to turn it off.", "進行中：要關閉請先停止。"},
    {"Running: a new place counts at the next Start.", "進行中：新地點在下次開始時生效。"},
    {"Sides: Host assigns. The host picks the sides.", "陣營：房主分配。由房主決定陣營。"},
    {"Start hosting first: then the players join and Start puts it in force.", "請先開房：玩家加入後，按開始即可生效。"},
    {"Starts Heroes vs Villains for everyone.", "為所有人開始英雄對反派。"},
    {"Stops Heroes vs Villains for everyone: back to Ready to start, the sides kept.", "為所有人停止英雄對反派：回到等待開始，陣營保留。"},
    {"The host started it; only the host stops it.", "房主已開始；只有房主能停止。"},
    {"The server checks every player.", "伺服器正在檢查每名玩家。"},
    {"This player's side: Left, Right or A switches it.", "這名玩家的陣營：左右鍵或 A 切換。"},
    {"Villain", "反派"},
    {"Your side. Hero: you play Link. Villain: a spirit no enemy sees, who takes over an enemy by running into it (as /side villain). The host sets how many may be Villains.", "你的陣營。英雄：扮演林克。反派（/side villain）：敵人看不見的幽魂，撞上即可附身。人數由房主定。"},
    {"Test alone", "單人測試"},
    {"Starts it with nobody else, to try it (the chat says \"hv setup: test alone\").", "沒有別人也開始，用來試玩（聊天欄會提示）。"},
    {"Match", "比賽"},
    {"Needs at least one Hero and one Villain", "至少需要一名英雄和一名反派"},
    {"Nobody to play against", "沒有對手"},
    {"Race mode is on: turn it off first", "競速模式開著：請先關掉"},
    {"The place is not one this kit knows", "這個版本不認識這個地點"},
    {"Your co-op release differs: run Update", "你的連線版本不同：請執行更新"},
    {"Your co-op release differs: run Update.", "你的連線版本不同：請執行更新。"},
    {"Your game is still checking its pack", "你的遊戲還在檢查角色包"},
    {"Your game is still checking its pack.", "你的遊戲還在檢查角色包。"},
    {"Your game is still reading its mods", "你的遊戲還在讀取模組"},
    {"Your game is still reading its mods.", "你的遊戲還在讀取模組。"},
    {"Your mods differ: open the Mods tab", "你的模組不同：請打開「模組」頁"},
    {"Your mods differ: open the Mods tab.", "你的模組不同：請打開「模組」頁。"},
    {"Your puppet pack is older: run Update", "你的角色包較舊：請執行更新"},
    {"Your puppet pack is older: run Update.", "你的角色包較舊：請執行更新。"},
    {"Your randomizer seed is not the host's", "你的隨機種子和房主的不一樣"},
    {"Your randomizer seed is not the host's.", "你的隨機種子和房主的不一樣。"},
    {"Pack older", "角色包較舊"},
    {"Reading mods", "讀取模組中"},
    {"Mods differ", "模組不同"},
    {"Other seed", "種子不同"},
    {"Other release", "版本不同"},
    {"{}: another co-op release", "{}：連線版本不同"},
    {"{}: checking...", "{}：檢查中…"},
    {"{}: mods differ from yours (Mods tab says which)", "{}：模組和你的不同（「模組」頁會列出）"},
    {"{}: mods not read yet", "{}：模組還沒讀完"},
    {"{}: plays another randomizer seed", "{}：用的是另一個隨機種子"},
    {"{}: puppet pack is older (enemies missing)", "{}：角色包較舊（缺少敵人）"},
    {"{}: puppet pack is older (no spirit)", "{}：角色包較舊（沒有幽魂）"},
    {"Cancel join", "取消加入"},
    {"Stays in your game: nothing is joined.", "留在自己的遊戲裡，不加入任何房間。"},
    {"Join without saving", "不存檔直接加入"},
    {"Joins now. What you did since your last save is lost.", "現在就加入。上次存檔之後的進度會遺失。"},
    {"Pastes the code, saves your game, joins, then loads your friend's save at the title.", "貼上邀請碼並存檔，加入後在標題畫面載入朋友的存檔。"},
    {"Saves your game, joins, then loads your friend's save from the title screen.", "先存檔再加入，然後從標題畫面載入朋友的存檔。"},
    {"Saves your game, joins your last co-op game, then loads your friend's save at the title.", "先存檔，加入上次的連線房間，再在標題畫面載入朋友的存檔。"},
    {"Every value: lives, respawns, rounds, ambush protection, Malice, names.", "全部數值：命數、重生、回合、防伏擊保護、惡意值、名字。"},
    {"Load your save first: the Place is checked against it.", "請先載入存檔：要按它來檢查地點。"},
    {"{} is not yet entered on this save: pick another Place.", "這個存檔還沒進過{}：請另選地點。"},
    {"Sets the values at once. Casual: the usual. Hunt: tougher Villains. Match: rounds.", "一次設好所有數值。休閒：常規。獵殺：反派更強。比賽：分回合。"},
    {"Whole world: everyone plays where they are. A dungeon: on Start everyone goes to its entrance, any age. Only dungeons this save has entered.", "整個世界：各人在原地遊玩。迷宮：開始時所有人到它的入口，年齡不限。只列出這個存檔進過的迷宮。"},
    {"{}: could not be sent", "{}：沒能發出去"},
    {"refused: {}", "被拒絕：{}"},
    {"Mods: yours differ from the host's ({}): see the Mods tab", "模組：你的和房主不一樣（{}）：看「模組」頁"},
    {"Mods: player {} ({}) has {} mods unlike yours", "模組：玩家 {}（{}）有 {} 個模組和你不一樣"},
    {"Mods: player {} has {} mods unlike yours", "模組：玩家 {} 有 {} 個模組和你不一樣"},
    {"Mods: player {} has {} mod unlike yours", "模組：玩家 {} 有 {} 個模組和你不一樣"},
    {"Mods: player {} ({}) has {} mod unlike yours", "模組：玩家 {}（{}）有 {} 個模組和你不一樣"},
    {"{} got the {} - you got one too!", "{} 拿到了{} —— 你也得到了一個！"},
    {"{} got the {} - you got them too!", "{} 拿到了{} —— 你也得到了！"},
    {"{} got the {}", "{} 拿到了{}"},
    {"{} found a Small Key ({}) - the group has {}", "{} 找到一把小鑰匙（{}）—— 隊伍現在有 {} 把"},
    {"{} got the map ({})", "{} 拿到了地圖（{}）"},
    {"{} got the compass ({})", "{} 拿到了指南針（{}）"},
    {"{} got the Boss Key ({})", "{} 拿到了 Boss 鑰匙（{}）"},
    {"{} got a Heart Container - your max health went up", "{} 得到一顆心之容器 —— 最大生命值提升了"},
    {"{} got a Heart Container", "{} 得到一顆心之容器"},
    {"{} got a Gold Skulltula token ({})", "{} 得到一枚金色骷髏蜘蛛徽章（{}）"},
    {"{} learned {}", "{} 學會了{}"},
    {"Synced with the group: {}", "已與隊伍同步：{}"},
    {"{} loaded a save - the group follows it ({} changed)", "{} 載入了存檔 —— 隊伍跟著切換（{} 項變化）"},
    {"...and {} more from the group", "……還有 {} 條隊伍的消息"},
    {"items", "道具"},
    {"songs", "歌曲"},
    {"keys", "鑰匙"},
    {"maps and compasses", "地圖和指南針"},
    {"heart containers", "心之容器"},
    {"tokens", "徽章"},
    {"other things", "其他東西"},
    {"Someone", "某人"},
    {"Pocket Cucco", "口袋咕咕雞"},
    {"Pocket Egg", "口袋蛋"},
    {"Bomb Bag Small", "小炸彈袋"},
    {"Bomb Bag Medium", "中炸彈袋"},
    {"Bomb Bag Large", "大炸彈袋"},
    {"Bombchus", "炸彈鼠"},
    {"Piece of Heart", "心之碎片"},
    {"Heart Container", "心之容器"},
    {"Small Key", "小鑰匙"},
    {"Boss Key", "Boss 鑰匙"},
    {"Longshot", "長鉤索"},
    {"Boomerang", "迴旋鏢"},
    {"Lens of Truth", "真實之鏡"},
    {"Magic Bean", "魔法豆"},
    {"Magic Bean Pack", "魔法豆袋"},
    {"Mask Keaton", "基頓面具"},
    {"Mask Skull", "骷髏面具"},
    {"Mask Spooky", "恐怖面具"},
    {"Mask Gerudo", "格魯德面具"},
    {"Mask Truth", "真實面具"},
    {"Mask Zora", "佐拉面具"},
    {"Mask Goron", "哥隆面具"},
    {"Mask Bunny", "兔子頭巾"},
    {"Weird Egg", "奇怪的蛋"},
    {"Chicken", "咕咕雞"},
    {"Zelda Letter", "薩爾達的信"},
    {"Weird Bottle", "奇怪的瓶子"},
    {"Empty Bottle", "空瓶"},
    {"Red Potion", "紅藥水"},
    {"Green Potion", "綠藥水"},
    {"Blue Potion", "藍藥水"},
    {"Fairy", "妖精"},
    {"Fish", "魚"},
    {"Milk", "牛奶"},
    {"Rutos Letter", "露多公主的信"},
    {"Poacher's Saw", "盜獵者的鋸"},
    {"Broken Goron's Sword", "折斷的大哥隆之劍"},
    {"Prescription", "處方"},
    {"Eyeball Frog", "眼球蛙"},
    {"Eyedrops", "眼藥水"},
    {"Claim Check", "取貨單"},
    {"Ocarina", "陶笛"},
    {"Stick", "木棒"},
    {"Nut", "堅果"},
    {"Bean", "豆子"},
    {"Hammer", "鎚子"},
    {"Slingshot", "彈弓"},
    {"Bow", "弓"},
    {"Arrow", "箭"},
    {"Scale", "鱗"},
    {"Gauntlet", "護手"},
    {"Shield", "盾"},
    {"Sword", "劍"},
    {"Stone", "寶石"},
    {"Medal", "徽章"},
    {"Fire", "火"},
    {"Ice", "冰"},
    {"Light", "光"},
    {"Forest", "森"},
    {"Water", "水"},
    {"Shadow", "暗"},
    {"Spirit", "魂"},
    {"Fairy Slingshot", "妖精彈弓"},
    {"Fairy Bow", "妖精弓"},
    {"Fire Arrows", "火箭"},
    {"Ice Arrows", "冰箭"},
    {"Light Arrows", "光箭"},
    {"Fairy Ocarina", "妖精陶笛"},
    {"Ocarina of Time", "時之陶笛"},
    {"Bombs", "炸彈"},
    {"Deku Nuts", "德庫堅果"},
    {"Deku Seeds", "德庫種子"},
    {"Deku Sticks", "德庫木棒"},
    {"Megaton Hammer", "巨力鎚"},
    {"Nayru's Love", "娜露之愛"},
    {"Din's Fire", "汀之炎"},
    {"Farore's Wind", "法羅之風"},
    {"Silver Scale", "銀鱗"},
    {"Golden Scale", "金鱗"},
    {"Kokiri's Emerald", "科吉里的翠玉"},
    {"Goron's Ruby", "哥隆的紅玉"},
    {"Zora's Sapphire", "佐拉的藍玉"},
    {"Forest Medallion", "森之徽章"},
    {"Fire Medallion", "火之徽章"},
    {"Water Medallion", "水之徽章"},
    {"Shadow Medallion", "暗之徽章"},
    {"Spirit Medallion", "魂之徽章"},
    {"Light Medallion", "光之徽章"},
    {"Gerudo Membership Card", "格魯德會員卡"},
    {"Giant's Knife", "巨人的小刀"},
    {"Hover Boots", "浮空靴"},
    {"Iron Boots", "鐵靴"},
    {"Silver Gauntlets", "銀護手"},
    {"Golden Gauntlets", "金護手"},
    {"Zelda's Lullaby", "薩爾達的搖籃曲"},
    {"Epona's Song", "艾波娜之歌"},
    {"Saria's Song", "薩莉亞之歌"},
    {"Sun's Song", "太陽之歌"},
    {"Song of Time", "時之歌"},
    {"Scarecrow's Song", "稻草人之歌"},
    {"Minuet of Forest", "森之小步舞曲"},
    {"Bolero of Fire", "火之波麗露"},
    {"Serenade of Water", "水之小夜曲"},
    {"Nocturne of Shadow", "暗之夜曲"},
    {"Requiem of Spirit", "魂之安魂曲"},
    {"Prelude of Light", "光之前奏曲"},
    {"Deku Tree", "德庫大樹"},
    {"Dodongo's Cavern", "多多哥洞窟"},
    {"Jabu-Jabu's Belly", "加布加布大人腹中"},
    {"Ganon's Castle", "加農城堡"},
    {"got the {} - you got one too!", "拿到了{} —— 你也得到了一個！"},
    {"got the {} - you got them too!", "拿到了{} —— 你也得到了！"},
    {"got the {}", "拿到了{}"},
    {"found a Small Key ({})", "找到一把小鑰匙（{}）"},
    {"got the map ({})", "拿到了地圖（{}）"},
    {"got the compass ({})", "拿到了指南針（{}）"},
    {"got the Boss Key ({})", "拿到了 Boss 鑰匙（{}）"},
    {"got a Heart Container", "得到一顆心之容器"},
    {"got a Gold Skulltula token ({})", "得到一枚金色骷髏蜘蛛徽章（{}）"},
    {"learned {}", "學會了{}"},
    {", the ", "、"},
    {", ", "，"},
    {" - you got one too!", " —— 你也得到了一個！"},
    {" - you got them too!", " —— 你也得到了！"},
    {" - your max health went up", " —— 最大生命值提升了"},
    {" - the group has {}", "—— 隊伍現在有 {} 把"},
    {"{} opened a chest", "{} 打開了一個寶箱"},
    {"{} got the heart container for everyone", "{} 拿到了心之容器，人人有份"},
    {"Goron's Bracelet", "哥隆手環"},
    {"Child's Clothes", "小孩的衣服"},
    {"Amiibo Mask", "Amiibo 面具"},
    {"Ruto's Letter", "露多公主的信"},
    {"Arrows", "箭"},
    {"Small Quiver", "小箭袋"},
    {"Medium Quiver", "中箭袋"},
    {"Large Quiver", "大箭袋"},
    {"Small Bullet Bag", "小彈丸袋"},
    {"Medium Bullet Bag", "中彈丸袋"},
    {"Large Bullet Bag", "大彈丸袋"},
    {"Small Nut Bag", "小堅果袋"},
    {"Medium Nut Bag", "中堅果袋"},
    {"Large Nut Bag", "大堅果袋"},
    {"Small Stick Bag", "小木棒袋"},
    {"Medium Stick Bag", "中木棒袋"},
    {"Large Stick Bag", "大木棒袋"},
    {"Child's Wallet", "小孩錢包"},
    {"Adult's Wallet", "大人錢包"},
    {"Giant's Wallet", "巨人錢包"},
    {"Stone of Agony", "痛苦之石"},
    {"Alarm Cucco", "警報咕咕雞"},
    {"Cojiro", "可吉羅"},
    {"Odd Mushroom", "奇怪蘑菇"},
    {"Odd Potion", "奇怪藥水"},
    {"Scrub's Business Seed", "德庫商人的種子"},
    {"Kokiri Boots", "科吉里靴"},
    {"Magic Meter", "魔法槽"},
    {"Double Magic Meter", "雙層魔法槽"},
    {"Double Defense", "雙層防禦"},
    {"Amiibo", "Amiibo"},
    {"Co-op Settings", "連線設定"},
    {"Options", "選項"},
    {"Colours", "顏色"},
    {"2 players", "2 人"},
    {"Solo", "單人"},
    {"Locked: beat Ganon", "未解鎖：擊敗加農"},
    {"Beat Ganon to unlock it: then play again with the hearts you had and tougher enemies.", "擊敗加農後解鎖：之後可以用當時的心數重玩，敵人也更強。"},
    {"Solo: your own saves. Multiplayer: separate saves for co-op. Switch on the title screen.", "單人：用你的存檔。連線：獨立的連線存檔。在標題畫面切換。"},
    {"Start a new file with this on: you keep your {} hearts, and enemies and bosses get 50% more life and 25% more damage for each level (up to NG+ {} now). In a game you host your level counts for everyone. Off: the game as it is.", "開啟後新開檔：保留 {} 顆心，每級敵人生命 +50%、傷害 +25%（最高 NG+ {}）。"},
    {"Press Leave, then join again.", "按「離開」，然後再加入一次。"},
    {"Press Leave.", "按「離開」。"},
    {"wrong join password", "加入密碼不對"},
    {"this host asks for its join password on its own network too", "這個房主在自己的網路上也要加入密碼"},
    {"wrong game build", "遊戲版本不一致"},
    {"server full", "房間滿了"},
    {"name taken", "名字被佔了"},
    {"bad name", "名字不合法"},
    {"wrong protocol version", "協定版本不一致"},
    {"the host took you out of the game", "房主把你踢出了遊戲"},
    {"the host banned you from this game", "房主在這個房間封禁了你"},
    {"The host took you out of the game.", "房主把你踢出了遊戲。"},
    {"The host banned you from this game.", "房主在這個房間封禁了你。"},
    {"You can Join again.", "你可以重新加入。"},
    {"Session ended", "房間已結束"},
    // Every other refusal, what to do next, and the other ends of a session (coop/net/src/client.cpp, link_end.cpp).
    {"Update to the host's Squadala version, then Join again.",
     "更新到房主的 Squadala 版本，然後重新加入。"},
    {"In the older kit, start start-squadala.sh from a terminal and say yes to the update.",
     "在較舊的套件裡，從終端機執行 start-squadala.sh，並同意更新。"},
    {"Run Update.bat in the older kit.",
     "在較舊的套件裡執行 Update.bat。"},
    {"Start Join.bat again with the new invite.",
     "用新的邀請重新啟動 Join.bat。"},
    {"Start Join.bat again and type the right one.",
     "重新啟動 Join.bat，輸入正確的密碼。"},
    {"The player with the older one: close the game, start Squadala again and say yes to the update.",
     "版本較舊的玩家：關閉遊戲，重新啟動 Squadala，並同意更新。"},
    {"The player with the older one: close the game, start start-squadala.sh from a terminal and say yes to the update.",
     "版本較舊的玩家：關閉遊戲，在終端機執行 start-squadala.sh，並同意更新。"},
    {"Both games need the same version of the game.",
     "雙方的遊戲版本必須相同。"},
    {"Join again when someone leaves.",
     "等有人離開後再加入。"},
    {"Pick another name in Multiplayer, Settings, You, then Join again.",
     "在「連線」的設定裡換一個名字，然後重新加入。"},
    {"Type a name in Multiplayer, Settings, You, then Join again.",
     "在「連線」的設定裡輸入名字，然後重新加入。"},
    {"Type the password the host sent you in the Password row, then Join again.",
     "在密碼一行輸入房主傳給你的密碼，然後重新加入。"},
    {"Ask the host for the new invite, then Join with it.",
     "向房主要新的邀請，然後用它加入。"},
    {"Ask the host for it, type it in the Password row, then Join again.",
     "向房主要密碼，在密碼一行輸入，然後重新加入。"},
    {"Ask the host, or try again later.",
     "問問房主，或稍後再試。"},
    {"Only games on the host's seed can join.",
     "只有使用房主種子的遊戲才能加入。"},
    {"Your game switches its mods to match at the title. Then Join again.",
     "你的遊戲會在標題畫面切換模組來配合。之後請重新加入。"},
    {"Match the host's mods (Mods tab), then Join again.",
     "讓模組和房主一致（「模組」頁），然後重新加入。"},
    {"Join again in a moment.",
     "稍等片刻再加入。"},
    {"Start the game again so it makes one, then Join again.",
     "重新啟動遊戲來產生金鑰，然後重新加入。"},
    {"Ask the host to update, then Join again.",
     "請房主更新，之後你再重新加入。"},
    {"The host ended the session.",
     "房主結束了房間。"},
    {"the host ended the session", "房主結束了房間"},
    {"The host ended the session", "房主結束了房間"},
    {"The connection was lost and could not be made again. Co-op stopped: choose Join again to retry.",
     "連線中斷，無法重新連上。連線已停止：選擇重新加入再試一次。"},
    {"The connection keeps dropping ({}). Co-op stopped: choose Join again to retry.",
     "和房主的連線一直中斷（{}）。連線已停止：選擇重新加入再試一次。"},
    {"timeout",
     "逾時"},
    {"closed by the host's server",
     "被房主的伺服器關閉"},
    {"no answer to the join",
     "加入沒有得到回應"},
    {"no route to the host",
     "無法連線到房主"},
    {"large packets lost",
     "較大的封包遺失"},
    {"too slow",
     "太慢"},
    {"server could not send",
     "伺服器無法傳送"},
    {"the host did not let you in (they said no, did not answer in time, or left; the official game may let in only players who played there before, for a while)",
     "房主沒有讓你加入（拒絕了、沒有及時回應或已離開；官方公開遊戲可能暫時只讓以前玩過的玩家加入）"},
    {"the host did not let you in (they said no, did not answer in time, or left; the official game may let in only players who played there before, for a while): ask them, or try again later",
     "房主沒有讓你加入（拒絕了、沒有及時回應或已離開；官方公開遊戲可能暫時只讓以前玩過的玩家加入）：問問房主，或稍後再試"},
    {"The host did not let you in (they said no, did not answer in time, or left; the official game may let in only players who played there before, for a while): ask them, or try again later",
     "房主沒有讓你加入（拒絕了、沒有及時回應或已離開；官方公開遊戲可能暫時只讓以前玩過的玩家加入）：問問房主，或稍後再試"},
    {"your mods differ from the host's, and a public game needs the same ones",
     "你的模組和房主不一樣，公開房間需要相同的模組"},
    {"your mods differ from the host's, and a public game needs the same ones: the chat names them. Your game switches what it can at the title (the Mods tab shows the rest); then join again",
     "你的模組和房主不一樣，公開房間需要相同的模組：聊天裡會列出。你的遊戲會在標題畫面切換能切換的（其餘見「模組」頁）；之後請重新加入"},
    {"the host's game is still checking its randomizer seed",
     "房主的遊戲還在檢查隨機種子"},
    {"the host's game is still checking its randomizer seed: join again in a moment",
     "房主的遊戲還在檢查隨機種子：稍等片刻再加入"},
    {"public games need this game's player key (player-key.txt in the kit), and it sent none",
     "公開房間需要你的玩家金鑰（套件裡的 player-key.txt），但遊戲沒有傳送"},
    {"public games need this game's player key (player-key.txt in the kit), and it sent none: start the game again so it makes one, then join again",
     "公開房間需要你的玩家金鑰（套件裡的 player-key.txt），但遊戲沒有傳送：重新啟動遊戲來產生金鑰，然後重新加入"},
    {"Older one: restart Squadala and say yes to the update.", "版本較舊的玩家：重啟 Squadala 並同意更新。"},
    {"Older one: run start-squadala.sh and say yes to the update.", "版本較舊的玩家：執行 start-squadala.sh 並同意更新。"},
    {"the host did not let you in",
     "房主沒有讓你加入"},
    {"the host did not let you in: ask them, or try again later",
     "房主沒有讓你加入：問問房主，或稍後再試"},
    {"The host did not let you in: ask them, or try again later",
     "房主沒有讓你加入：問問房主，或稍後再試"},
    {"the host plays another randomizer seed than this game (or none)",
     "房主的隨機種子和你的不同（或只有一方使用種子）"},
    {"the host plays another randomizer seed than this game (or none): only games on the host's seed join",
     "房主的隨機種子和你的不同（或只有一方使用種子）：只有使用房主種子的遊戲才能加入"},
    {"public games need this game's player key",
     "公開房間需要你的玩家金鑰，但遊戲沒有傳送"},
    {"public games need this game's player key: it sent none, start the game again so it makes one, then join again",
     "公開房間需要你的玩家金鑰，但遊戲沒有傳送：重新啟動遊戲來產生金鑰，然後重新加入"},
    {"the server did not ask for the join password",
     "伺服器沒有要求加入密碼"},
    {"the server did not ask for the join password: the host's server is older, or someone answered for it",
     "伺服器沒有要求加入密碼：房主的伺服器版本較舊，或有人冒充它回應"},
    {"another co-op version",
     "連線版本不同"},
    {"another co-op version: this game and the host's are different releases; run Update.bat in the older kit so both have the newest",
     "連線版本不同：你的遊戲和房主的不是同一版本；在較舊的套件裡執行 Update.bat，讓雙方都是最新版"},
    {"your enemy files differ from the host's",
     "你的敵人檔案和房主不一樣"},
    {"your enemy files differ from the host's: only games with the same enemy files join; both need the same Squadala version and the same enemy settings",
     "你的敵人檔案和房主不一樣：只有敵人檔案相同的遊戲才能加入；雙方需要相同的 Squadala 版本和敵人設定"},
    {"wrong join password: ask the host for it, type it in the Password row and press Join again",
     "加入密碼不對：向房主要密碼，在密碼一行輸入，再按加入"},
    {"wrong join password: ask the host for it, then join again in the Multiplayer tab",
     "加入密碼不對：向房主要密碼，然後在「連線」頁重新加入"},
    {"the host restarted its server (it has a new join password now)",
     "房主重新啟動了伺服器（現在有新的加入密碼）"},
    {"the host restarted its server (it has a new join password now): ask the host for the new invite, then join with it in the Multiplayer tab",
     "房主重新啟動了伺服器（現在有新的加入密碼）：向房主要新的邀請，然後在「連線」頁用它加入"},
    {"the server did not ask for the join password, so the game did not join it unencrypted (every session has a password and is encrypted)",
     "伺服器沒有索取加入密碼，所以遊戲沒有以未加密的方式連入（每個房間都有密碼並且加密）"},
    {"wrong protocol version: this game and the server are different releases; the player with the older one: close the game, start Squadala again and say yes to the update",
     "協定版本不一致：你的遊戲和伺服器不是同一版本；版本較舊的玩家：關閉遊戲，重新啟動 Squadala，並同意更新"},
    {"wrong protocol version: this game and the server are different releases; the player with the older one: close the game, start start-squadala.sh from a terminal and say yes to the update",
     "協定版本不一致：你的遊戲和伺服器不是同一版本；版本較舊的玩家：關閉遊戲，在終端機執行 start-squadala.sh，並同意更新"},
    {"another co-op version: this game and the host's are different releases; the player with the older one: close the game, start Squadala again and say yes to the update",
     "連線版本不同：你的遊戲和房主的不是同一版本；版本較舊的玩家：關閉遊戲，重新啟動 Squadala，並同意更新"},
    {"another co-op version: this game and the host's are different releases; the player with the older one: close the game, start start-squadala.sh from a terminal and say yes to the update",
     "連線版本不同：你的遊戲和房主的不是同一版本；版本較舊的玩家：關閉遊戲，在終端機執行 start-squadala.sh，並同意更新"},
    // (the refusal's full sentence: see the Simplified table)
    {"wrong protocol version: this game and the server are different releases; run Update.bat in every kit, the host's too",
     "協定版本不一致：遊戲和伺服器不是同一版本；請在每份套件裡都執行 Update.bat，房主的也要"},
    {"wrong join password: ask the host for it, then start Join.bat again and type it",
     "加入密碼不對：向房主要密碼，然後重新啟動 Join.bat 輸入"},
    {"this host asks for its join password on its own network too: type the password the host sent you, then join again",
     "這個房主在自己的網路上也要加入密碼：輸入房主傳給你的密碼，再加入一次"},
    {"The host took you out of the game: you can join again", "房主把你踢出了遊戲：可以再加入"},
    {"The host banned you from this game", "房主在這個房間封禁了你"},
    {"You were kicked by a vote", "投票把你踢出了遊戲"},
    {"You were kicked by a vote.", "投票把你踢出了遊戲。"},
    {"You were kicked by an admin", "管理員把你踢出了遊戲"},
    {"You were kicked by an admin.", "管理員把你踢出了遊戲。"},
    {"You were banned by an admin", "管理員在這個房間封禁了你"},
    {"You were banned by an admin.", "管理員在這個房間封禁了你。"},
    {"A downed player waits for a revive: on or off, bleed-out time, revive hold and hearts.", "倒地的玩家等人救起（按住 B）：開關、等待時間、按住多久、恢復的紅心。"},
    {"Let them in or refuse them on the Lobby's Let in page.", "在大廳的放行頁同意或拒絕。"},
    {"the host took you out of the game: you can join again", "房主把你踢出了遊戲：可以再加入"},
    {"the server did not ask for the join password, so the game did not join it unencrypted (every session has a password and is encrypted): the host's server is an older build, or someone on the way answered for it",
     "伺服器沒有索取加入密碼，所以遊戲沒有以未加密的方式連入（每個房間都有密碼並且加密）：房主的伺服器是舊版本，或者途中有程式替它應答了"},
    {"the host restarted its server (it has a new join password now): ask the host for the new invite, then start Join.bat again with it",
     "房主重啟了伺服器（現在有新的加入密碼）：向房主要新的邀請，然後重新用新密碼啟動 Join.bat"},
    {"unknown reason", "未知原因"},
    {"{} items", "{} 件道具"},
    {"{} songs", "{} 首歌曲"},
    {"{} keys", "{} 把鑰匙"},
    {"{} maps and compasses", "{} 份地圖和指南針"},
    {"{} heart containers", "{} 顆心之容器"},
    {"{} tokens", "{} 枚徽章"},
    {"{} other things", "{} 樣其他东西"},
    {"Your friend's game turned this one away: {}", "朋友的房間拒絕了這次加入：{}。"},
    // (public games, 0.11.8)
    {"Game", "遊戲"},
    {"Private game", "私人遊戲"},
    {"Public game", "公開遊戲"},
    {"Official public game", "官方公開遊戲"},
    {"Public games", "公開遊戲"},
    {"Page", "頁"},
    {"This mod came without a description.", "這個模組沒有附帶說明。"},
    {"Turn the page", "翻頁"},
    {"Left and Right (or A) turn the page of games.", "左右鍵（或A）翻到上一頁或下一頁的遊戲。"},
    {"Public games ({})", "公開遊戲（{}）"},
    {"Applies at your next Host: stop hosting, then start again.", "下次建立房間時生效：先停止，再重新建立。"},
    {"Your public game's name in Public games: 3 to 24 letters, digits, - or _. A ready one is offered; change it if you like.", "你的公開遊戲的名字：3 到 24 個字母、數字、- 或 _，已給現成的一個，可改。"},
    {"Starts a public game on this PC: it shows in Public games, and anyone can join without a password.", "在這台電腦上開始公開遊戲：它會顯示在「公開遊戲」中，任何人無需密碼即可加入。"},
    {"No public games right now. Host one and choose Public game.", "現在沒有公開遊戲。建立一個，並選擇「公開遊戲」。"},
    {"Can't reach the game list. Check your internet connection, then press Refresh.", "無法連線遊戲列表。請檢查網路連線，然後按「重新整理」。"},
    {"No network here. Check your internet connection, then press Refresh.", "這裡沒有網路。請檢查網路連線，然後按「重新整理」。"},
    {"The game list's server in Co-op Settings (Relay) is not right. Clear it to use the kit's own.", "連線設定中的遊戲列表伺服器（中轉）不正確。清空它即可使用套件內建的。"},
    {"Needs the host's password", "需要房主的密碼"},
    {"You need to update", "你需要更新"},
    {"The host needs to update", "房主需要更新"},
    {"Full", "已滿"},
    {"Type the host's password on the Multiplayer tab.", "請在「多人遊戲」頁輸入房主的密碼。"},
    {"This game needs the host's password. Type it, then Join.", "這個遊戲需要房主的密碼。輸入後按「加入」。"},
    {"Connecting...", "連線中…"},
    {"In a session", "已在房間中"},
    {"Copy answer code", "複製應答碼"},
    {"Copy invite code", "複製邀請碼"},
    {"Players (just you)", "玩家：只有你"},
    {"Leave (not in a session)", "離開（不在房間中）"},
    {"Not in a session", "不在房間中"},
    {"Started with the game", "連線隨遊戲啟動"},
    {"Restart the game to change it", "重新啟動遊戲才能更改"},
    // menu-parity-0119: Co-op settings' host rows, and the pause tab's rows that had no line
    {"Approve joins", "入場審核"},
    {"Gold Skulltulas", "金色骷髏蜘蛛"},
    {"Shared", "共享"},
    {"Not shared", "不共享"},
    {"This game: Shared.", "本局：共享。"},
    {"This game: Not shared.", "本局：不共享。"},
    // The Gold Skulltulas row's help, joined (coop_pause_menu.cpp HostRuleLines).
    {"Applies at your next Host: stop hosting, then start again. This game: Shared.", "下次建立房間時生效：先停止，再重新建立。本局：共享。"},
    {"Yours, for the next game you host. This game: Shared.", "你下次開房時使用的設定。本局：共享。"},
    {"Applies at your next Host: stop hosting, then start again. This game: Not shared.", "下次建立房間時生效：先停止，再重新建立。本局：不共享。"},
    {"Yours, for the next game you host. This game: Not shared.", "你下次開房時使用的設定。本局：不共享。"},
    {"Shared: one token pickup counts for everyone. Applies at your next Host.", "共享：一人拾取徽章，所有人都計數。下次開房時生效。"},
    {"Not shared: everyone counts their own. Applies at your next Host.", "不共享：各人只計自己的。下次開房時生效。"},
    {"PvP", "玩家互傷"},
    {"Down but not out", "倒地復活"},
    {"Bleed-out time", "倒地時限"},
    {"Revive hold", "復活按住"},
    {"Revive hearts", "復活心數"},
    {"Yours, for the next game you host.", "你下次開房時使用的設定。"},
    {"On: whoever joins waits for your OK (Let in on Your game). Applies at your next Host.", "開啟：申請加入的人要等你同意（「你的房間」裡放行）。下次開房時生效。"},
    {"On: attacks hurt the other players too. Changes at once for everyone in your game.", "開啟：攻擊也會傷到其他玩家。在你的房間裡立即對所有人生效。"},
    {"On: at no hearts a player goes down, no Game Over. Hold B beside them to revive them.", "開啟：沒心的玩家倒地爬行而非死亡，他人在旁按住 B 救起。對全房間生效。"},
    {"How long a downed player waits for a revive before the Game Over: 10 to 240 seconds.", "倒地的玩家等待救起的時間，過後遊戲結束：10 到 240 秒。"},
    {"How long B is held beside a downed player to revive them (0.5 to 10 seconds, as /dbno hold).", "在倒地玩家旁邊按住B復活所需的時間（0.5到10秒，同 /dbno hold）。"},
    {"Wait for the party", "等待隊友"},
    {"On: at a boss door a banner says to wait for missing players. Nobody is stopped.", "開啟：Boss 門的橫幅會提示等待未到的玩家（不會阻攔任何人）。"},
    {"Says whether players are told to wait for the party in this game.", "顯示這個房間是否提示玩家等待隊友。"},
    {"The host only: tells players to wait for the party before a boss door, or stops it.", "僅房主：開啟或關閉 Boss 門前等待隊友的提示。"},
    {"The hearts a revived player gets back (0.5 to 20, as /dbno hearts).", "被復活的玩家恢復的心數（0.5到20，同 /dbno hearts）。"},
    {"Sent: the chat says what changed.", "已發送：聊天會說明改了什麼。"},
    {"Password: ", "密碼："},   // (the Join view's password field while typed, still empty)
    {"Join this game", "加入這個遊戲"},
    {"This is you", "這是你"},
    {"Mute voice for all", "全房屏蔽語音"},
    {"Mute chat for all", "全房屏蔽聊天"},
    {"Paste answer code", "貼上應答碼"},
    {"Paste code and join", "貼上邀請碼並加入"},
    {"Copy network address", "複製同一網路那一行"},
    {"Host again", "重新開房"},
    {"Waiting for the host", "等待房主"},
    {"Room: {}", "房間：{}"},
    {"Copy room: {}", "複製房間：{}"},
    {"Players ({})", "玩家：{}"},
    {"Let in {}", "放行 {}"},
    {"Let in anyway", "仍放行"},
    {" on ", "，日期 "},
    {": the ban list matches them. Press to take it back.", "：封鎖名單中有他。按此撤回。"},
    {"Banned", "已封鎖"},
    {". Press to unban them.", "。按此解除封鎖。"},
    {"Let in {} (+{})", "放行 {}（+{}）"},
    {"More players ({}/{})", "更多玩家（{}/{}）"},
    {"Local games ({})", "本機房間（{}）"},
    {"Online games ({})", "線上房間（{}）"},
    {"Next page ({}/{})", "下一頁（{}/{}）"},
    {"Password: {}", "密碼：{}"},
    {"Teleport to {}", "傳送到 {}"},
    {"Kick {}", "踢出 {}"},
    {"A again: kick {}", "再按A：踢出 {}"},
    {"A again: ban {}", "再按A：封禁 {}"},
    {"Refuse {}", "拒絕 {}"},
    {"+{} more ask", "還有 {} 人申請"},
    {"+{} more asks", "還有 {} 人申請"},
    {"Letting in {}.", "已放行 {}。"},
    {"Refusing {}.", "已拒絕 {}。"},
    {"{} of {}", "{} / {}"},
    {"{} seconds", "{} 秒"},
    {"{} second", "{} 秒"},
    {"{} players", "{} 人"},
    {"{} ask to join", "{} 人申請加入"},
    {"{}  This network", "{}  本網路"},
    {"{}  Public", "{}  公開"},
    {"{}  Public, password", "{}  公開，需密碼"},
    {"{}  Steam friend", "{}  Steam 好友"},
    {"Start a new file with this on: you keep your {} hearts, and enemies and bosses get 50% more life and 25% more damage for each level (up to NG+ {} now). Here the host's level counts, not yours. Off: the game as it is.", "開啟後新開檔：保留 {} 顆心，每級敵人生命 +50%、傷害 +25%（最高 NG+ {}）。這裡按房主的等級計算，不按你的。關：原版遊戲。"},
    {"Start a new file with this on: you keep your {} hearts, and enemies and bosses get 50% more life and 25% more damage for each level (up to NG+ {} now). This server has no host: your level does not count here. Off: the game as it is.", "開啟後新開檔：保留 {} 顆心，每級敵人生命 +50%、傷害 +25%（最高 NG+ {}）。這個伺服器沒有房主：你的等級在這裡不算。關：原版遊戲。"},
    {"Join {}", "加入 {}"},
    {"Joined {}", "已加入 {}"},
    {"With {}", "與 {}"},
    {"teleport: {} is busy (loading, a cutscene, a talk or in the air); try again soon", "傳送：{} 正忙（讀盤、過場、對話或空中）；稍後再試"},
    {"teleport: {} said no", "傳送：{} 拒絕了"},
    {"teleport: {} is in a boss fight; no teleport there", "傳送：{} 正在打 BOSS；那裡不能傳送"},
    {"teleport: {} is not in the game", "傳送：{} 不在遊戲裡"},
    {"teleport: {} refused (reason {})", "傳送：{} 拒絕了（原因 {}）"},
    // Unstuck and Come back where I left (coop_teleport.cpp, coop_teleport_game.cpp)
    {"Unstuck", "脫困"},
    {"To the nearest entrance here (in a boss fight: your boss room spot). Close the menu to go.", "去這裡最近的入口（打 Boss 時：你在 Boss 房間的位置）。關上選單就過去。"},
    {"Close the menu to use Unstuck", "關上選單就會脫困"},
    {"Unstuck works once your game is loaded", "等你的遊戲載入好才能脫困"},
    {"No Unstuck during a cutscene or a talk", "過場或對話時不能脫困"},
    {"No Unstuck during a round", "對局中不能脫困"},
    {"No Unstuck while you are being fought", "有人在和你打的時候不能脫困"},
    {"No Unstuck while you are down", "倒地時不能脫困"},
    {"No Unstuck while you are carried", "被人抬著時不能脫困"},
    {"Put the player down first, then use Unstuck", "先把那位玩家放下，再脫困"},
    {"Unstuck is ready again in {} s", "{} 秒後才能再次脫困"},
    {"Stand on the ground first, then use Unstuck", "先站到地面上，再脫困"},
    {"No Unstuck during your boss fight", "打 Boss 的時候不能脫困"},
    {"Unstuck knows no entrance for this place", "不知道這個地方的入口，無法脫困"},
    {"Unstuck does not work right now", "現在不能脫困"},
    {"Unstuck could not move you", "脫困沒能移動你"},
    {"Unstuck stopped: the menu stayed open", "脫困已停下：選單一直開著"},
    {"Unstuck stopped: your form did not end", "脫困已停下：你的變身沒有結束"},
    {"You are back at your spot in the boss room", "你回到了 Boss 房間裡你的位置"},
    {"You are back at the entrance: walk in through the boss door", "你回到了入口：從 Boss 門走進去"},
    {"You are back at the entrance", "你回到了入口"},
    {"You kept falling: back at your spot in the boss room", "你一直掉下去：已回到 Boss 房間裡你的位置"},
    {"You kept falling: back at the entrance", "你一直掉下去：已回到入口"},
    {"You kept falling: now beside {}", "你一直掉下去：已到 {} 身邊"},
    {"You are back where you left off", "你回到了上次離開的地方"},
    {"The host's save is coming: load a save once the chat says Success.", "房主的存檔馬上到：等聊天顯示 Success 再載入存檔。"},
    {"You joined with a file loaded: the host's save is coming. To play from the host's progress, go back to the title and load a save once the chat says Success.", "你帶著存檔加入：房主的存檔馬上到。想用房主進度，回標題等 Success 再載入。"},
    {"The host's save came, but this game could not switch to it (see the log): play your own save.", "房主的存檔到了，但這個遊戲切不過去（見日誌）：先玩你自己的存檔。"},
    {"The host's save could not be written (see the log): play your own save.", "房主的存檔寫不進去（見日誌）：先玩你自己的存檔。"},
    {"The host's save came damaged; it is sent again after the host's next save.", "房主的存檔到了但已損壞；房主下次存檔後會重發。"},
    {"The host's save could not be read (see the log): play your own save, or join again.", "房主的存檔讀不出來（見日誌）：先玩你自己的存檔，或重新加入。"},
    {"With {} players", "與 {} 人"},
    {"With {} player", "與 {} 人"},
    {"Looking for games...", "正在找房間…"},
    {"Play in a friend's game or a public game. You play on their save.", "加入朋友的房間或公開房間。你在他們的存檔裡遊玩。"},
    {"Start a game on this PC; your friends join it. They play on your save.", "在這台電腦上建立房間，朋友加入。他們在你的存檔裡遊玩。"},
    {"Your name, voice, chat key, controller, map.", "你的名字、語音、聊天鍵、控制器、地圖。"},
    {"Back to the title.", "返回標題畫面。"},
    {"Joins the last game you were in, with the same code, while your friend still hosts it.", "用同一個邀請碼加入你上次所在的房間（朋友還開著的話）。"},
    {"Public", "公開"},
    {"Private", "私人"},
    {"Public, password", "公開，需密碼"},
    {"Who can join", "誰能加入"},
    {"Code", "邀請碼"},
    {"Enter a code or address", "輸入邀請碼或位址"},
    {"Paste a code", "貼上邀請碼"},
    {"Type an address", "輸入位址"},
    {"A friend's code, or a room name, IP or PC name.   B: Back   Y: Refresh", "朋友的邀請碼，或房間名、IP 或電腦名。   B：返回   Y：重新整理"},
    {"The host sees it on their Your game page. Type it with the on-screen keys, or on the keyboard.", "房主會在他的開房畫面看到它。用「字母」輸入，或用鍵盤。"},
    {"Joins the game with this password.", "用這個密碼加入房間。"},
    {"Your friend sends you the code from Invite a friend. Copy it, then press A here.", "朋友會在他的開房畫面看到邀請碼。複製後在這裡按 A。"},
    {"A room name, an IP address or a PC name, typed with the on-screen keys or on the keyboard.", "房間名、IP 位址或電腦名，用「字母」輸入或用鍵盤。"},
    {"The host's join password, if their game has one.", "房主的加入密碼（如果他的房間設了的話）。"},
    {"Paste a code or type an address first.", "請先貼上邀請碼或輸入位址。"},
    {"Private: friends join with the code you send. Public: listed in Join a game.", "私人：朋友用你發的邀請碼加入。公開：顯示在「加入房間」裡。"},
    {"Your game's name in Join a game: 3 to 24 letters, digits, - or _.", "你的房間在「加入房間」裡的名稱：3 到 24 個字母、數字、- 或 _。"},
    {"You are in a friend's game: leave it first (Join a game).", "你在朋友的房間裡：請先離開（「加入房間」）。"},
    {"Starts your game on this PC. They play on your save.", "在這台電腦上開房。他們在你的存檔裡遊玩。"},
    {"Page {}/{}", "第 {}/{} 頁"},
    {"Your friend types it after picking your game. A shows it.", "朋友選了你的房間後輸入它。按 A 顯示。"},
    {"For friends on your home network: copies one line they paste in Enter a code.", "給同一家庭網路的朋友：複製一行，他在「輸入邀請碼或位址」裡貼上。"},
    {"Only when your friend's game shows an answer code: copy it, then press A here.", "只在朋友的房間顯示應答碼時用：複製後在這裡按 A。"},
    {"Ends your game for everyone in it. Back keeps it going.", "為房裡所有人結束房間。「返回」則繼續開著。"},
    {"Not started with Start Squadala: close the game and start the kit with Start Squadala.", "未透過 Start Squadala 啟動：請關閉遊戲，用 Start Squadala 啟動工具包。"},
    {"Asking the relay...", "正在詢問中轉…"},
    {"No network here", "這裡沒有網路"},
    {"No relay set", "未設中轉"},
    {"Go back to the title screen first: the saves switch there.", "先回標題畫面：存檔是在那裡切換的。"},
    {"Leave the multiplayer game first: the saves switch with no session.", "先離開連線房間：不在房間時才切換存檔。"},
    {"Multiplayer saves: load a save to play them.", "連線存檔：載入一個存檔來玩。"},
    {"Solo saves: load a save to play them.", "單人存檔：載入一個存檔來玩。"},
    {"Multiplayer saves.", "連線存檔。"},
    {"Solo saves.", "單人存檔。"},
    {"Multiplayer saves for now: the choice could not be kept (see the log).", "暫用連線存檔：此選擇未能保存（見日誌）。"},
    {"Solo saves for now: the choice could not be kept (see the log).", "暫用單人存檔：此選擇未能保存（見日誌）。"},
    {"Saves can only be switched in this game's own menu.", "存檔只能在本遊戲自己的選單裡切換。"},
    {"The game has not opened its saves yet.", "遊戲還沒開啟存檔。"},
    {"The multiplayer saves could not be made (see the log).", "建不了連線存檔（見日誌）。"},
    {"The saves could not be switched (see the log).", "存檔切換不了（見日誌）。"},
    {"Resync from host: only a guest in a session can ask for the host's save.", "重新取得房主存檔：只有在房間裡的客人能要。"},
    {"Resync from host: the host's save is already on its way.", "重新取得房主存檔：房主的存檔已經在路上。"},
    {"Resync from host: the host's save is coming. Go back to the title and load it once the chat says Success.", "重新取得房主存檔：房主的存檔馬上到。回標題畫面，等聊天顯示 Success 再載入。"},
    {"Resync from host: the host's save is coming. Load a save once the chat says Success.", "重新取得房主存檔：房主的存檔馬上到。等聊天顯示 Success 再載入存檔。"},
    {"Resync from host: this game cannot switch its save folder (see the log).", "重新取得房主存檔：這個遊戲切不了存檔目錄（見日誌）。"},
    {"Co-op did not start.", "連線沒有啟動。"},
    {"Copy your friend's code first, then choose Paste code and join.", "先複製朋友的邀請碼，再選「貼上邀請碼並加入」。"},
    {"No last game to join again: paste your friend's code.", "沒有上次的房間可回：貼上朋友的邀請碼。"},
    {"The server is not up yet", "伺服器還沒起來"},
    {"No VPN address found", "找不到 VPN 位址"},
    {"No network address found", "找不到網路位址"},
    {"No relay is set in coop-options.ini (relay = ...), so a room name has nowhere to be found. Ask your host for their whole room@relay line and paste it.", "coop-options.ini 沒設中轉（relay = ...），房名找不到。向房主要 room@relay 整行。"},
    {"The clipboard could not be read: no clipboard tool. Press Ctrl+V while typing, install wl-clipboard (Wayland) or xclip (X11), or type the code.", "讀不了剪貼簿：裝 wl-clipboard（Wayland）或 xclip（X11），或打字時按 Ctrl+V。"},
    {"The clipboard could not be read: no clipboard tool. Press Ctrl+V here, or install wl-clipboard (Wayland) or xclip (X11), then press this again.", "讀不了剪貼簿：裝 wl-clipboard（Wayland）或 xclip（X11），或在此按 Ctrl+V。"},
    {"No clipboard here", "這裡沒有剪貼簿"},
    {"Co-op: {} player", "連線：{} 人"},
    {"Co-op: {} players", "連線：{} 人"},
    {"Other version", "版本不同"},
    {"The answer code was taken.", "已接受應答碼。"},
    {"The clipboard could not be read: copy the text again, then Paste.", "讀不了剪貼簿：重新複製文字，再按「貼上」。"},
    {"The clipboard has no text.", "剪貼簿裡沒有文字。"},
    {"The clipboard has no text this setting can take.", "剪貼簿裡沒有這項設定能用的文字。"},
    {"No room left in this field.", "這一欄放不下了。"},
    {"That is not a value this setting can have.", "這項設定不接受這個值。"},
    {"Match type", "對戰類型"},
    {"Rounds", "回合制"},
    {"Open world: Heroes play the game, Villains try to stop them; no score, no clock. Rounds: timed, a side wins.", "開放世界：英雄推進遊戲，反派設法阻止；沒有計分，沒有時限。回合制：限時進行，分出勝負。"},
    {"The Heroes beat the game!", "英雄通關了遊戲！"},
    {"The Villains stopped the Heroes!", "反派擋住了英雄！"},
    {"You are a Hero now.", "你現在是英雄。"},
    {"You are a Villain now.", "你現在是反派。"},
    {"You were taken out: you are a Villain now.", "你被擊倒了：你現在是反派。"},
    {"You are a Villain once the host starts.", "房主開始後，你就是反派。"},
    {"Run into an enemy to take it over.", "撞上敵人即可附身。"},
    {"Left stick press: leave an enemy, or hop to the next Hero.", "按下左搖桿：離開敵人，或跳到下一位英雄。"},
    {"The host lowered the number of Villains: you are a Hero now.", "房主減少了反派人數：你現在是英雄。"},
    {"Heroes vs Villains is off: you are a Hero again.", "英雄對反派已關閉：你又是英雄了。"},
    {"The round is over.", "本回合結束。"},
    {"The round is over: the Heroes win.", "本回合結束：英雄獲勝。"},
    {"The round is over: the Villains win.", "本回合結束：反派獲勝。"},
    {"Your side won.", "你的一方贏了。"},
    {"Heroes vs Villains has started.", "英雄對反派已開始。"},
    {"Heroes vs Villains has stopped.", "英雄對反派已停止。"},
    {"Heroes vs Villains is ready for the host to start.", "英雄對反派已就緒，等房主開始。"},
    {"Heroes vs Villains is off.", "英雄對反派已關閉。"},
    {"Your game is not ready for Heroes vs Villains.", "你的遊戲還沒準備好英雄對反派。"},
    {"Turn Heroes vs Villains on first: Host a game, or Game modes.", "請先開啟英雄對反派：在建立房間或遊戲模式裡。"},
    {"Spirit: stick flies, X up, B down, left stick press hops to a Hero", "靈體：搖桿飛行，X 上升，B 下降，按下左搖桿跳到英雄"},
    {"Spirit: A goes up a ladder or through a crawlspace", "靈體：A 爬梯子或鑽洞"},
    {"Starts it with nobody else, to try it.", "不用別人，獨自開始試玩。"},
    {"teleport: that is you", "傳送：那就是你"},
    {"teleport: nobody else is here", "傳送：這裡沒有別人"},
    {"teleport: could not move Link (no Link yet, or boss rooms are off: LICHII_COOP_BOSS=0)", "傳送：沒能移動林克（還沒有林克，或關了 BOSS 房間：LICHII_COOP_BOSS=0）"},
    {"teleport: the game did not start the map change; stand on firm ground (not in the air or the water) and type /teleport again", "傳送：遊戲沒有開始換地圖；站在實地上（別在空中或水裡）再輸入一次 /teleport"},
    {"The text was longer than this setting takes ({}): the end was left out.", "文字比這項設定能放的長（{}）：末尾被截掉了。"},
    {"That text is longer than this setting takes ({}): nothing was changed.", "文字比這項設定能放的長（{}）：沒有改動。"},
    {"Microphone", "麥克風"},
    {"New Game+", "新遊戲+"},
    {"Saves", "存檔"},
    {"New Game+ off.", "新遊戲+：關"},
    {"New Game+ {}: start a new file to play it (your hearts carry over).", "新遊戲+ {}：開個新存檔才能玩（心數會帶過去）。"},
    {"Left and Right: less or more of it, {} a press (0 to 255).", "左右鍵：調小或調大，每按一次 {}（0 到 255）。"},
    {"The microphone your voice is recorded from. Default: the one set in Longshot. Left and Right change it.", "錄音用的麥克風。預設跟隨遊戲設定的麥克風；陶笛也用它。左右鍵試選。"},
    // (0.11.8's screens, DrHammer79's PR #308: the Multiplayer page, co-op's menu, the Original game switch)
    {"Co-op failed", "連線失敗"},
    {"Turned away", "被拒"},
    {"Turned away: the help says why.", "被拒：原因見說明。"},
    {"Starting to host...", "正在開房…"},
    {"Browse games", "瀏覽房間"},
    {"Settings and look", "設定與外觀"},
    {"Hosting: {}", "房間中：{}"},
    {"just you", "只有你"},
    {"This network", "本網路"},
    {"Change join password", "更改加入密碼"},
    {"Could not start", "沒能開始"},
    {"Refresh", "重新整理"},
    {"None match the search or Show", "沒有符合搜尋或「顯示」的房間"},
    {"Online", "線上"},
    {"Forward the port to this PC", "把連接埠轉發到這台電腦"},
    {"Only this network can join", "只有本網路能加入"},
    {"Strict router: try a relay", "路由器嚴格：試試中轉"},
    {"Room", "房間"},
    {"Invite code", "邀請碼"},
    {"Coming...", "即將產生…"},
    {"Players in", "已加入人數"},
    {"None", "無"},
    {"Hidden", "已隱藏"},
    {"Asking to join", "申請加入"},
    {"List my room", "公開列出我的房間"},
    {"Auto-rejoin", "自動重連"},
    {"Match the host's mods", "與房主模組一致"},
    {"On: joining uses the host's gameplay mods, yours return after. Public games need it.", "開啟：加入時使用房主的玩法模組，之後換回你的。公開房間需要開啟。"},
    {"The arena: a sealed room, or Hyrule Field at dusk if your story has reached it.", "競技場：封閉的房間；劇情到了以後，也可選黃昏的海拉魯平原。"},
    {"Trying...", "重試中…"},
    {"Release", "版本"},
    {"Join password", "加入密碼"},
    {"New join password", "新的加入密碼"},
    {"Relay", "中轉"},
    {"Search", "搜尋"},
    {"Your room name", "你的房間名"},
    {"Room name", "房間名"},
    {"Letter", "字母"},
    {"Delete", "刪除"},
    {"Space", "空格"},
    {"Open games", "可加入的房間"},
    {"This version", "同一版本"},
    {"All games", "全部房間"},
    {"Most players", "人多的在前"},
    {"Fewest players", "人少的在前"},
    {"Name", "按名稱"},
    {"Your join password: friends type it with your room name or address. A shows it in groups of five, A again hides it. Share it in DMs only.", "你的加入密碼：朋友輸入房間名或位址時一起填。按A五字一組顯示，再按隱藏。"},
    {"Allow", "放行"},
    {"Refuse", "拒絕"},
    {"A new join password; Enter gives it to your game. Players who join from now on need it; players already in stay. 6 to 128 characters, no spaces.", "新加入密碼，輸入後 Enter。之後加入的人需要它；不能有空格，最多 128 字元。"},
    {"In your friend's game", "在朋友的房間裡"},
    {"Joining your friend's game", "正在加入朋友的房間"},
    {"Room or address", "房間或位址"},
    {"The host's room name, IP address or PC name. With one copied, press this to paste it.",
     "房主的房間名、IP 位址或電腦名。已複製邀請碼或位址？按此項即可貼上。"},
    {"The host's join password: they see it on their Your game page (Who can join).", "房主的加入密碼：房主在自己的連線頁能看到。"},
    {"Type the room name or address first.", "先輸入房間名或位址。"},
    {"List", "列表"},
    {"Only the games whose name, or whose host's name, holds these letters.", "只顯示名稱或房主名字裡含有這些字的房間。"},
    {"Show", "顯示"},
    {"All games; only those you can join (your version, not full); or all of your version.", "全部房間；只顯示你能加入的（同一版本，還有空位）；或同一版本的全部房間。"},
    {"Sort", "排序"},
    {"The most players first, the fewest first, or by name.", "人多的在前、人少的在前，或按名稱。"},
    {"Ask again", "重新取得"},
    {"Asks the relay for its public rooms again.", "重新向中轉取得公開房間。"},
    {"Forgets the games heard and listens again: the ones still hosting come back within 2 seconds.", "忘掉已發現的房間並重新監聽：仍在開的房間 2 秒內會回來。"},
    {"Fills in the Join page with this game: then Join (with its password, if it asks one).", "把這個房間填進加入頁：然後按加入（如果要密碼就輸入）。"},
    {"This game is full, or runs another version of co-op.", "這個房間滿了，或者用的是另一個連線版本。"},
    {"The relay that finds rooms. Type another (host or host:port); empty: ours.", "按名稱找房間、列出公開房間的中轉。清空用套件內建的；也可填 主機 或 主機:連接埠。"},
    {"The name friends type to join: 3 to 24 letters, digits, - or _. Empty: a join code.", "開房時房間在中轉上的名稱：3 到 24 個字母、數字、- 或 _。留空則用邀請碼。"},
    {"On: Browse games lists your named room. Off: friends need its name.", "開啟：「瀏覽房間」會列出你命名的房間。關閉：朋友要知道房間名。"},
    {"Joins your last friend's game again by itself: after the game starts or the connection drops.", "自動重進上次朋友的房間：啟動幾秒後、以及沒離開卻斷線時。關閉則手動。"},
    {"Damage taken", "受到傷害"},
    {"How much of an enemy's hit your own Link takes. Only yours: nobody else changes.", "你的林克受到敵人攻擊時承受多少。只影響你自己。"},
    {"Saves, New Game+, the original game, Auto-rejoin and Damage taken.", "存檔、New Game+、原版遊戲、自動重連和受到傷害。"},
    {"Password on this network", "本網路要密碼"},
    {"Not needed", "不需要"},
    {"Needed", "需要"},
    {"Not needed: on your network, VPN or tunnel no password. Only if you trust it.", "不需要：內網玩家不加密碼即可加入。只在你信任的網路用（VPN/連接埠轉發也算）。"},
    {"Original game", "原版遊戲"},
    {"From the next start: no co-op, looks or mods; saves are kept. Undo it in F1.", "下次啟動起，連線與附加項全部關閉，遊戲回到原樣；存檔不受影響，F1 裡可改回。"},
    {"Relay: host or host:port (letters, digits, . and -; a port from 1 to 65535). It was not changed.", "中轉：主機或 主機:連接埠（字母、數字、. 和 -；連接埠 1 到 65535）。沒有改動。"},
    {"Room name: 3 to 24 letters, digits, - or _. It was not changed.", "房間名：3 到 24 個字母、數字、- 或 _。沒有改動。"},
    {"Nothing to paste: copy the room name or address first. You can also type it.", "沒有可貼上的：先複製房間名或位址。也可以直接輸入。"},
    {"The name the other players see over your Link and in the chat: 1 to 16 characters.", "其他玩家在你的林克頭上和聊天裡看到的名字：1 到 16 個字元。"},
    {"Start the game again to finish: {}", "重新啟動遊戲即可完成：{}"},
    {"it comes back as the original game.", "它會以原版遊戲回來。"},
    {"co-op and its extras come back.", "連線和附加功能會回來。"},
    {"Co-op, its menus, Link's look, the pack and mods are all off.", "連線、它的選單、林克的外觀、資源包和模組全部關閉。"},
    {"Co-op and its extras are on.", "連線和附加功能已開啟。"},
    {"Turn it off and start the game again to have co-op and the extras back.", "關掉它並重新啟動遊戲，連線和附加功能就會回來。"},
    {"Everything this kit adds stays off: the game plays as it came. Your saves are not touched.", "這個套件加的東西全部關閉：遊戲按原樣執行。你的存檔不受影響。"},
    {"It counts from the next start.", "從下次啟動起生效。"},
    {"Co-op stopped", "連線已停止"},
    {"You cannot join that game again.", "你不能再加入那個房間。"},
    {"Check the room and the join password, then Join again.", "檢查房間和加入密碼，然後重新加入。"},
    {"New join password: players who join from now on need it.", "新的加入密碼：之後加入的玩家需要它。"},
    {"The join password was not changed.", "加入密碼沒有改動。"},
    {"Not sent: co-op is not connected.", "沒有傳送：連線未連接。"},
    {"No game found on this network. Pick one in Browse games, or host one.", "本網路沒有找到房間。在「瀏覽房間」裡選一個，或者自己開房。"},
    {"Host or Join to play together again.", "開房或加入，就能再一起玩。"},
    {"VPN line", "VPN 那一行"},
    {"network line", "同一網路那一行"},
    {"Search: {}", "搜尋：{}"},
    {"Show: {}", "顯示：{}"},
    {"Sort: {}", "排序：{}"},
    {"Room or IP: {}", "房間或IP：{}"},
    {"To: {}", "目標：{}"},
    {"Again: kick {}", "再點：踢出 {}"},
    {"Again: ban {}", "再點：封禁 {}"},
    {"Join (port {})", "加入（連接埠 {}）"},
    {"Forward UDP {} to this PC", "把 UDP {} 轉發到這台電腦"},
    {"This network ({})", "本網路（{}）"},
    {"Turns {} away. They can ask again.", "拒絕 {}。對方可以再申請。"},
    {"{} asks to join your game. Lets them in.", "{} 申請加入你的遊戲。放行。"},
    {"{} asks to join your game.", "{} 申請加入你的遊戲。"},
    // design-host-approval-unanswered P2: the host's held knock line (CoopLobbyTab::KnockBanner)
    {"{} asks to join. Open the menu (-) to answer.", "{} 申請加入。打開選單（-）來回應。"},
    {"{} asks to join.", "{} 申請加入。"},
    {"{} and {} more ask to join. Open the menu (-) to answer.", "{} 和另外 {} 人申請加入。打開選單（-）來回應。"},
    {"{} and {} more ask to join.", "{} 和另外 {} 人申請加入。"},
    {"{} asks for a password", "{} 需要密碼"},
    {"NG+ {}", "NG+ {}"},
    {"Could not write {}.", "寫不了 {}。"},
    {"Turned away: {}", "被拒：{}"},
    {"Your name is in use in that game: joined with{} after it.", "你的名字在那個房間裡已被使用：已在後面加上{}加入。"},
    {"Letting {} in.", "正在放行 {}。"},
    {"{} was turned away.", "已拒絕 {}。"},
    {"No {} yet", "還沒有 {}"},
    {"Copied the {}", "已複製 {}"},
    {"Joining {}...", "正在加入 {}…"},
    {"Pasted: {} characters.", "已貼上：{} 個字元。"},
    {"Letter: < {} >", "字母：< {} >"},
    {"No PC called {} was found. To join a room by its name, set a relay first: Co-op Settings, Relay. Or type the host's IP address.", "沒找到叫 {} 的電腦。按名加入需先設中轉（連線設定 > 中轉），或填房主 IP。"},
    {"Room {}: friends type it in Join a game (IP address), with your join password.", "房間 {}：朋友在「加入房間」（IP 位址）裡輸入它，再加上你的加入密碼。"},
    // (0.11.9, ui-tabs: the - menu tabs, Customize Eyes and Hair, the colour mixer)
    {"Eyes", "眼睛"},
    {"Hair", "頭髮"},
    {"The colour of the eyes, on your Link and seen by the other players.", "眼睛的顏色，在你的林克身上，其他玩家也看得到。"},
    {"The colour of the hair and the brows, on your Link and seen by the other players.", "頭髮和眉毛的顏色，在你的林克身上，其他玩家也看得到。"},
    {"Link", "林克"},
    {"Shields", "盾牌"},
    {"Swords", "劍"},
    {"Boots and gauntlets", "靴子與護手"},
    {"Cap Trim", "帽子飾邊"},
    {"Eye Colour", "眼睛顏色"},
    {"Hair Colour", "頭髮顏色"},
    // (npc-customize: a Character Select character's own Customize page)
    {"Character", "角色"},
    {"Clothing Colour", "衣服顏色"},
    {"Clothing Colour 2", "衣服顏色 2"},
    {"Clothing Colour 3", "衣服顏色 3"},
    {"Equipment", "裝備"},
    {"Shown", "顯示"},
    {"Left and Right change it.", "左右鍵切換。"},
    {"The colour of your character's hair and brows. The other players see it too.", "你的角色的頭髮和眉毛的顏色，其他玩家也看得到。"},
    {"The colour of your character's eyes. The other players see it too.", "你的角色的眼睛的顏色，其他玩家也看得到。"},
    {"Your character's sword, shield and other gear shown or hidden.", "顯示或隱藏你的角色的劍、盾牌和其他裝備。"},
    {"Hylian Shield Frame", "海利亞之盾邊框"},
    {"Y: page", "Y：翻頁"},   // (Character Select's Customize screen's title, more than one page)
    {"A: Fine-tune", "A：調色"},
    {"Master Sword Hilt", "大師之劍劍柄"},
    {"Hue", "色相"},
    {"Saturation", "飽和度"},
    {"Brightness", "亮度"},
    {"Customize", "自訂"},
    {"This character has no colour options", "這個角色沒有顏色選項"},
    {"Characters tab", "角色分頁"},
    {"{} degrees", "{} 度"},
    {"Left and Right: round the colour wheel, {} degrees a press (red, yellow, green, cyan, blue, magenta, red).", "左右鍵：沿色輪轉動，每按一次 {} 度（紅、黃、綠、青、藍、洋紅、紅）。"},
    {"Left and Right: from grey (0%) to the full colour (100%), {}% a press.", "左右鍵：從灰色（0%）到全彩（100%），每按一次 {}%。"},
    {"Left and Right: from black (0%) to the brightest (100%), {}% a press.", "左右鍵：從黑色（0%）到最亮（100%），每按一次 {}%。"},
    {"{} (page {} of {})", "{}（第 {}/{} 頁）"},
    {"Your game", "你的房間"},
    {"Leave this game first (Your game page).", "請先離開（「你的房間」頁）"},
    {"Leave this game first.", "請先離開這個房間。"},
    {"Your game: {} asks", "你的房間：{} 申請加入"},
    {"Your game: {} ask", "你的房間：{} 人申請加入"},
    {"Find a game", "找房間"},
    {"Co-op failed: why", "連線失敗：原因"},
    {"Co-op settings", "連線設定"},
    {"Host settings", "房間設定"},
    {"{} (host)", "{}（房主）"},
    {"Controls", "操作"},
    // Difficulty in Co-op settings, /difficulty and the Commands page's new lines (row 226)
    {"Difficulty", "難度"},
    {"Automatic", "自動"},
    {"Enemy life", "敵人生命"},
    {"Enemy damage", "敵人傷害"},
    {"Enemies", "敵人數量"},
    {"Level", "難度等級"},
    {"Scale with players", "隨人數提升"},
    {"On: the level grows as more players join. Off: the level's own values, whoever joins or leaves.", "開：人越多，難度越高。關：固定為所選難度，不隨人數變化。"},
    {"Only the host can change it.", "只有房主能更改。"},
    {"How much life enemies have: 25% to 500% of the game's, in steps of 25.", "敵人的生命：遊戲原本的 25% 到 500%，每次 25。"},
    {"Damage enemies deal to players: 25% to 400% of the game's.", "敵人對玩家造成的傷害：遊戲原本的 25% 到 400%，每次 25。"},
    {"Boss life", "BOSS 生命"},
    {"Boss damage", "BOSS 傷害"},
    {"Life bosses have: 25% to 500%. Equal to Enemy life, it follows it.", "BOSS 的生命：25% 到 500%。和敵人生命相同時會跟著它變。"},
    {"Damage bosses deal: 25% to 400%. Equal to Enemy damage, it follows it.", "BOSS 造成的傷害：25% 到 400%。和敵人傷害相同時會跟著它變。"},
    {"In force: enemies", "當前：敵人"},
    {"In force: bosses", "當前：BOSS"},
    {"Boss life / damage now. A boss fight keeps the values it had at the boss's first hit.", "當前 BOSS 的生命 / 傷害。BOSS 戰沿用第一次打中 BOSS 時的數值。"},
    {"Custom values", "自訂數值"},
    {"Your own values: enemy life, damage and number, and boss life and damage.", "自己設數值：敵人的生命、傷害和數量，以及 BOSS 的生命和傷害。"},
    {"How many enemies: 100% as in the game, 200% double, up to 300%.", "敵人數量：100% 是遊戲原本的，200% 每個旁邊多一個，最多 300%，每次 25。"},
    {"This game's server does not say a difficulty: enemies as in the game.", "這個房間的伺服器沒有給出難度：敵人和原版一樣。"},
    {"Only the host can change the difficulty, while hosting.", "只有正在開房的房主能更改難度。"},
    {"The host only: how long a downed player waits for a revive, 10 to 240 seconds.", "僅房主：倒地的玩家等待救起的時間，10 到 240 秒。"},
    {"The host only: how long B is held to revive, 0.5 to 10 seconds (halves allowed).", "僅房主：救起時要按住 B 多久，0.5 到 10 秒（可以用半秒）。"},
    {"The host only: the hearts a revived player gets (halves allowed).", "僅房主：被救起的玩家得到幾顆心（可以用半顆）。"},
    {"difficulty: the server has not said it yet", "難度：伺服器還沒有給出"},
    {"difficulty: only the host can change it", "難度：只有房主能更改"},
    {"difficulty: /difficulty auto, easy, normal or hard, /difficulty scale on or off, or /difficulty custom <life> <damage> <enemies> (life 25-500, damage 25-400, enemies 100-300, steps of 25)", "難度：/difficulty auto、easy、normal 或 hard，/difficulty scale on 或 off，或 /difficulty custom <生命> <傷害> <敵人數量>（生命 25-500，傷害 25-400，敵人數量 100-300，每次 25）"},
    // The help of every co-op row the - page shows (help-lines, 0.11.10)
    {"Co-op's own menu: what co-op is doing now, with Host, Join, Stop and Leave.",
     "連線自己的選單：目前狀態，以及建立、加入、停止、離開。"},
    {"Copies your game's room name or code. Send it to your friends so they can join.",
     "複製你房間的名稱或邀請碼，傳給朋友就能加入。"},
    {"Lets in the first player who asks to join your game.",
     "讓第一個請求加入的玩家進入你的房間。"},
    {"Starts hosting a game on this PC now. Your friends play on your save.",
     "現在在這台電腦上開房。朋友使用你的存檔遊玩。"},
    {"Pastes the answer code a friend sent you back, so they can come in.",
     "貼上朋友傳回的應答碼，讓他進入。"},
    {"Copies this game's answer code. Send it to the host so they can let you in.",
     "複製本遊戲的應答碼，傳給房主讓他放你進去。"},
    {"Everyone in the game. Pick a player to see what you can do.",
     "房間裡的所有人。選一名玩家查看可用操作。"},
    {"Players who ask to join your game: let them in or refuse them.",
     "請求加入你房間的玩家：放行或拒絕。"},
    {"Back to the rows before. B does the same.",
     "返回上一層。按 B 效果相同。"},
    {"Refuses the first player who asks to join your game.",
     "拒絕第一個請求加入的玩家。"},
    {"Joins with the code you copied. You play on the host's save; yours are not touched.",
     "使用你複製的邀請碼加入。你在房主的存檔上遊玩，自己的存檔不動。"},
    {"Joins the last game you played in again.",
     "再次加入你上次玩的房間。"},
    {"Copies your address on this network. Friends paste it in Join a game's Room row.",
     "複製同一網路的朋友用來加入你的連線資訊。"},
    {"Copies your address on your VPN. Friends paste it in Join a game's Room row.",
     "複製 VPN 裡的朋友用來加入你的連線資訊。"},
    {"The next page of players.",
     "下一頁玩家。"},
    {"The host's controls for this player: mute them for everyone, kick or ban.",
     "房主對這名玩家的操作：為所有人靜音、踢出或封鎖。"},
    {"Takes you to this player.",
     "傳送到這名玩家身邊。"},
    {"Mutes this player's voice for you only, or lets you hear it again.",
     "只為你靜音這名玩家的語音，或重新聽到。"},
    {"Hides this player's chat for you only, or shows it again.",
     "只為你隱藏這名玩家的聊天，或重新顯示。"},
    {"Mutes this player's voice for everyone, or unmutes it.",
     "為所有人靜音這名玩家的語音，或取消靜音。"},
    {"Mutes this player's chat for everyone, or unmutes it.",
     "為所有人屏蔽這名玩家的聊天，或取消屏蔽。"},
    {"Type the room name your friend gave you, or their address (192.168.1.5:27510).",
     "輸入朋友給你的房間名稱。"},
    {"Type the game's join password, if it has one.",
     "輸入房間的加入密碼（如果有）。"},
    {"Joins that room with the password typed.",
     "使用輸入的密碼加入該房間。"},
    {"This game: type its join password if it has one, then join.",
     "這個房間：有密碼就先輸入，然後加入。"},
    {"Joins this game with the password typed.",
     "使用輸入的密碼加入這個房間。"},
    {"The next page of games.",
     "下一頁房間。"},
    {"When on, co-op joins the game again by itself if the connection drops.",
     "開啟後，連線中斷時連線會自動重新加入房間。"},
    {"Shows your game's join password, or hides it again.",
     "顯示你房間的加入密碼，或重新隱藏。"},
    {"Type a new join password, at least 6 characters. Players who join from now on need it.",
     "輸入新的加入密碼。之後加入的玩家需要它。"},
    {"Type the port your game uses when you host. Hosting starts again on it.",
     "輸入你開房時使用的連接埠。房間會在該連接埠重新開啟。"},
    {"Type the relay's address to see its public rooms. It is saved.",
     "輸入中繼的位址以查看它的公開房間。會被儲存。"},
    {"Type words to find rooms with them in their names.",
     "輸入文字，尋找名稱中含有它的房間。"},
    {"Lists the games on your network.",
     "列出你網路裡的房間。"},
    {"Lists the public rooms online.",
     "列出線上的公開房間。"},
    {"Looks for games again.",
     "重新尋找房間。"},
    {"When on, your game's room is listed online while you host, so anyone can find it.",
     "開啟後，你開房時房間會列在網路上，任何人都能找到。"},
    {"Switches between the public rooms online and the games on your network.",
     "在線上公開房間和本網路房間之間切換。"},
    {"Which games the list shows: all, open ones, or this version only.",
     "列表顯示哪些房間：全部、開放的，或僅此版本。"},
    {"The list's order: most players, fewest players, or by name.",
     "列表的順序：人數最多、人數最少，或按名稱。"},
    {"Type the room name your game has when you host. It is saved.",
     "輸入你開房時的房間名稱。會被儲存。"},
    {"This page's rows are on the list. Right or A to pick one.",
     "這一頁的選項在右邊的列表裡。按右或 A 選擇。"},
    // (the port's state on the details list, the "(you)" after the own name,
    // the turned-away line's endings: pieces of lines the module composes)
    {"open", "開放"},
    {"shut", "未開放"},
    {" Leave.", " 請先離開。"},
    {" Leave, then join again.", " 請先離開，稍後再加入。"},
    {"{}  < {} of {} >", "{}  < {}/{} >"},

    // D-pad directions page (Settings > Controls > D-pad)
    {"D-pad", "十字鍵"},
    {"L + D-pad", "L + 十字鍵"},
    {"Standard", "預設"},
    {"Age", "年齡"},
    {"Child", "幼年"},
    {"Adult", "成年"},
    {"Buttons", "按鍵"},
    {"Up", "上"},
    {"Down", "下"},
    {"Left", "左"},
    {"Right", "右"},
    {"Mask or Lens", "面具或真實之鏡"},
    {"Navi", "娜薇"},
    {"Nothing", "無"},
    {"Magic Beans", "魔法豆"},
    {"Bottle 1", "瓶子 1"},
    {"Bottle 2", "瓶子 2"},
    {"Bottle 3", "瓶子 3"},
    {"Bottle 4", "瓶子 4"},
    {"Keaton Mask", "基頓面具"},
    {"Skull Mask", "骷髏面具"},
    {"Spooky Mask", "恐怖面具"},
    {"Bunny Hood", "兔子頭巾"},
    {"Goron Mask", "哥隆面具"},
    {"Zora Mask", "佐拉面具"},
    {"Gerudo Mask", "格魯德面具"},
    {"Mask of Truth", "真實面具"},
    {"What the D-pad does as a child and as an adult, also with L held.", "設定幼年和成年時十字鍵各方向的功能，按住 L 還有四個。"},
    {"Left and Right (or A) turn the page of Controls.", "左右鍵（或 A）翻到操作的另一頁。"},
    {"Child and adult Link each have their own directions.", "幼年和成年林克各有自己的方向設定。"},
    {"Used with L held. Once one is set, R opens the item choice at this age, not L.", "L + 十字鍵：按住 L 時的另外四個。本年齡設了其中一個後，道具選擇改用 R 開啟，不再用 L。"},
    {"An action or item, used at once on ZR. The D-pad picture shows only Navi here.", "動作或已有的道具：放到 ZR 並立即使用。遊戲的十字鍵圖案在這一格只能畫娜薇，其他的不顯示。"},
    {"An action or item, used at once on ZR. Navi keeps one direction without L.", "動作或已有的道具：放到 ZR 並立即使用。娜薇總會保留一個不按 L 的方向。"},
    {"Navi must keep one direction. Put her on another one first, then change this one.", "娜薇必須保留一個方向。請先把她放到別的方向，再改這一個。"},
    // the rows and shorter helps of 0.15.2 (Race goal, Multiplayer fights, Hide and seek, Heroes vs Villains)
    {"Hide and seek", "捉迷藏"},
    {"Villains hide as enemies. A Hero's hit on a real enemy costs half a heart.", "反派扮成敵人躲藏，英雄來找。英雄打到真正的敵人會失去半顆心。"},
    {"Every value: match type, lives, respawns, ambush protection, Malice, names.", "所有數值：比賽類型、命數、重生、防伏擊保護、惡意和名字。"},
    {"Everyone counts down 3, 2, 1, then one clock runs. Medallions are said as they are won.", "所有人一起倒數 3、2、1，然後共用一個計時。獲得徽章時會通報。"},
    {"For one stick: with a ranged item out, the left stick aims. Inverted: up is down.", "給單搖桿手柄用：拿出遠程道具時，左搖桿用來瞄準。反向：上下顛倒。"},
    {"Ganon", "加農"},
    {"Hero: you play Link. Villain: a spirit who takes over an enemy by running into it.", "英雄：扮演林克。反派：幽魂，撞上敵人即可附身。"},
    {"How tough the enemies are for everyone: Easy, Normal, Hard or Custom.", "所有人的敵人強度：簡單、普通、困難或自定義。"},
    {"Multiplayer fights", "多人戰鬥"},
    {"On: set it up here; Start puts it in force. Villains are spirits who take over enemies.", "開：在這裡準備，按「開始」後生效。反派是能附身敵人的幽魂。"},
    {"Open world: Villains try to stop the Heroes, no clock. Rounds: timed, a side wins.", "開放世界：反派設法阻止英雄，沒有時限。回合制：限時進行，分出勝負。"},
    {"Players pick: each picks a side. Host assigns: the host sets them on the rows below.", "玩家自選：各人自選陣營。房主分配：房主在下面各行設定。"},
    {"Race goal", "競速目標"},
    {"Race mode is on: turn it off first (stop hosting too if you host the race).", "競速模式已開啟：請先關閉（如果競速房間是你開的，還要停止開房）。"},
    {"Says the Heroes vs Villains round: the time left, or who won. Open world has no rounds.", "報告英雄對反派的本回合：剩餘時間或勝方。開放世界沒有回合。"},
    {"Says whether this game's fights have their multiplayer changes.", "報告本房間的戰鬥是否使用多人改動。"},
    {"Six medallions", "六枚徽章"},
    {"Start race", "開始競速"},
    {"Stops Heroes vs Villains for everyone. The setup and the sides are kept.", "為所有人停止英雄對反派。設定和陣營會保留。"},
    {"The host only, in Rounds: starts a round for everyone, or ends it with no winner.", "僅房主，回合制時：為所有人開始一回合，或結束它而不分勝負。"},
    {"The host only: turns the fights' multiplayer changes on or off, from the next fight.", "僅房主：開啟或關閉戰鬥的多人改動，從下一場戰鬥起生效。"},
    {"This week's Trial", "本週試煉"},
    {"Villains at once (1 to 15). Automatic: one for two Heroes. Lowered: the newest go.", "同時的反派人數（1 到 15）。自動：每兩名英雄一名。調低時，最新的反派變回英雄。"},
    {"What ends each player's race in the next one you start.", "你下次開始的競速中，每位玩家達成什麼算完成。"},
    {"Whole world: play where you are. A dungeon: Start takes everyone there.", "整個世界：在原地遊玩。迷宮：開始時把所有人帶到那裡。"},
    // ---- A390: the rows the walk of every menu found still in English (tests/hookshot/i18n_walk_test.cpp) ----
    {"A colour for each part of your gear. Left and Right try colours; A picks your own.", "裝備的每個部分都能換顏色。左右鍵試顏色；按 A 自選。"},
    {"A raise by time", "定時升起"},
    {"A room name, or the host's IP address or PC name, with its port and the join password.", "房間名，或房主的 IP 地址或電腦名，加上連接埠和加入密碼。"},
    {"A search, what to show and the order, and Refresh.", "搜尋、顯示內容和排序，以及重新整理。"},
    {"After first hit", "首次命中後"},
    {"Aim with the left stick", "用左搖桿瞄準"},
    {"All open", "全部開放"},
    {"Ambush protection", "防伏擊保護"},
    {"Answers the last player who wrote to you alone.", "只回覆最後給你發私信的玩家。"},
    {"Anyone (public list)", "任何人（公開列表）"},
    {"Anyone joins, no password; your address stays hidden. Players can change your save.", "任何人都能加入，無需密碼；你的地址保持隱藏。玩家可以改動你的存檔。"},
    {"Applies at your next Host: stop hosting, then start again. This game: Off.", "下次開房時生效：先停止開房，再重新開始。本房間：關。"},
    {"Applies at your next Host: stop hosting, then start again. This game: On.", "下次開房時生效：先停止開房，再重新開始。本房間：開。"},
    {"Arena", "競技場"},
    {"As a Villain's spirit: raises one more of the enemy beside you, as Y does.", "化為反派之魂時：像按 Y 一樣，在身旁再召出一隻敵人。"},
    {"As a child", "童年時"},
    {"As an adult", "成年時"},
    {"Ask about new players", "新玩家需詢問"},
    {"Asks the host's game for its state again, when yours looks out of step.", "當你的遊戲看起來不同步時，向房主重新索取遊戲狀態。"},
    {"Auto", "自動"},
    {"Auto: own monitor each if there are enough, else shared. Used when you press Start or Place the windows.", "自動：顯示器夠用就每人一台，否則共用。按「開始」或「擺放窗口」時使用。"},
    {"Banners and fanfares", "橫幅和號角聲"},
    {"Body", "身體"},
    {"Bonus life", "額外復活機會"},
    {"Cap trim on hoods", "兜帽鑲邊用帽飾色"},
    {"Casual", "休閒"},
    {"Character by age", "按年齡選角色"},
    {"Checking...", "檢查中……"},
    {"Checklist", "準備清單"},
    {"Choose who is who, check every player, then Start it for everyone.", "分配好身份，檢查每位玩家，然後為所有人開始。"},
    {"Coat", "毛色"},
    {"Come back where I left", "回到離開時的位置"},
    {"Connection", "連接"},
    {"Copies the invite code your friends paste in Join a game.", "複製邀請碼，讓朋友在「加入房間」裡貼上。"},
    {"Copy address", "複製地址"},
    {"Copy address: VPN", "複製地址：VPN"},
    {"Copy address: network", "複製地址：本地網路"},
    {"Copy setup", "複製設定"},
    {"Counts as engaged", "算作交戰"},
    {"Earned", "需解鎖"},
    {"Elsewhere: talk or read a sign within a minute to go. Not in cutscenes or boss fights.", "其他地方：一分鐘內與人交談或讀告示牌即可前往。過場動畫或 Boss 戰中不行。"},
    {"Ends your game for everyone in it (asks first).", "為所有人結束你的房間（會先確認）。"},
    {"Enemy hearts", "敵人紅心"},
    {"Epona", "艾波娜"},
    {"Epona: Coat", "艾波娜：毛色"},
    {"Epona: Mane and tail", "艾波娜：鬃毛和尾巴"},
    {"Epona: Saddle", "艾波娜：馬鞍"},
    {"Epona: Eyes", "艾波娜：眼睛"},
    {"Every part back to the game's own colours.", "所有部分恢復遊戲原本的顏色。"},
    {"Feat rewards", "成就獎勵"},
    {"Feats", "成就"},
    {"Fight lock time", "戰鬥鎖定時間"},
    {"Fill my part", "準備好我的部分"},
    {"For a controller with one stick: while the slingshot, bow, boomerang, hookshot or longshot is out, the left stick aims instead of moving Link. Inverted: up and down swapped while aiming. Off: the left stick always moves Link.", "給單搖桿控制器用：拿出彈弓、弓、回旋鏢、鉤爪或長鉤爪時，左搖桿用來瞄準而不是移動林克。反向：瞄準時上下顛倒。關：左搖桿始終移動林克。"},
    {"For friends on your home network: copies one line with this PC's address.", "給家裡同一網路的朋友：複製一行帶本機地址的內容。"},
    {"Free", "自由"},
    {"Free: windows as the game opens them. Used when you press Start or Place the windows.", "自由：窗口按遊戲打開時的樣子。按「開始」或「擺放窗口」時使用。"},
    {"Friendly fire", "隊友傷害"},
    {"Friends", "朋友"},
    {"Friends join with your code or room name and the password. Nobody else can.", "朋友用你的邀請碼或房間名加密碼加入。其他人無法加入。"},
    {"Friends with the code", "有邀請碼的朋友"},
    {"Friends: Join a game, Paste code", "朋友用邀請碼加入"},
    {"Game modes", "遊戲模式"},
    {"Game rules", "遊戲規則"},
    {"Games near you", "附近的房間"},
    {"Games on this PC", "本機上的遊戲"},
    {"Ganon's Tower", "加農之塔"},
    {"Get Heroes vs Villains ready: sides, rules, then Start once everyone is in.", "準備英雄對反派：分邊、規則，等所有人進來後開始。"},
    {"Glow", "光暈"},
    {"Go", "開始"},
    {"Hearts for a banish", "驅逐可得紅心"},
    {"Hero", "英雄"},
    {"Hero respawns", "英雄重生"},
    {"Heroes vs Villains", "英雄對反派"},
    {"Host only, with Sides: Host assigns. /side #2 villain picks by number.", "僅房主可用，分邊為「房主指定」時：/side #2 villain 按編號指定。"},
    {"How many games run on this PC, this one included: a player and a controller each (2 to 4). This game is player 1 with controller 1 and the keyboard.", "本機運行幾個遊戲（含本遊戲）：每個一名玩家和一個控制器（2 到 4）。本遊戲是 1 號玩家，用 1 號控制器和鍵盤。"},
    {"How many may be Villains at once (1 to 15). Automatic: one for every two Heroes. Lowered: the newest Villains become Heroes.", "同時最多幾名反派（1 到 15）。自動：每兩名英雄一名反派。調低時，最新的反派會變回英雄。"},
    {"How many taken enemies a Villain may lose (1 to 20, or Unlimited).", "一名反派最多可以失去幾個附身的敵人（1 到 20，或無限）。"},
    {"How tough the enemies are: Easy, Normal, Hard or Custom, scaled with the players or not.", "敵人強度：簡單、普通、困難或自訂，可選是否按人數縮放。"},
    {"Inverted", "反向"},
    {"Invite a friend", "邀請朋友"},
    {"Item pickups", "拾取物"},
    {"Joins a friend's game with their code. You play on their save; yours are not touched.", "用邀請碼加入朋友的房間。玩的是對方的存檔；你的存檔不會被改動。"},
    {"Keep 16:9 (black bars)", "保持 16:9（黑邊）"},
    {"Kit", "套裝"},
    {"Layout", "布局"},
    {"Leather and boots", "皮革和靴子"},
    {"Leave game first", "請先離開房間"},
    {"Changes to the other side when Heroes vs Villains is on.", "開啟英雄對反派時，切換到另一方。"},
    {"On: get it ready here, then Start puts it in force for everyone. A Villain is a spirit no enemy sees: it takes over an enemy by touch and fights the Heroes.", "開：在這裡準備好，再按開始，對所有人生效。反派是敵人看不見的幽靈：碰到敵人就附身，和英雄戰鬥。"},
    {"The host only: starts Heroes vs Villains with one player, as a test.", "僅房主：用一名玩家開始英雄對反派，用於測試。"},
    {"Your Link plays a gesture everyone sees. Moving stops it.", "你的林克做一個大家都能看到的動作。移動即停止。"},
    {"Leave, hop", "離開、跳轉"},
    {"Leaves the game; the player in it longest hosts it then (asks first).", "離開房間；在場最久的玩家接任房主（會先確認）。"},
    {"Leaves your friend's game (asks first).", "離開朋友的房間（會先確認）。"},
    {"Leaves your friend's game and returns to the title screen and your own saves.", "離開朋友的房間，回到標題畫面和你自己的存檔。"},
    {"Left and Right (or A) turn the page of Heroes vs Villains values.", "左右鍵（或 A）翻看英雄對反派的數值頁。"},
    {"Left and Right (or A) turn the page of feats.", "左右鍵（或 A）翻看成就頁。"},
    {"Left and Right (or A) turn the page: the setup, the players, the checklist.", "左右鍵（或 A）翻頁：設定、玩家、準備清單。"},
    {"Left and Right try colours. A: mix your own.", "左右鍵試顏色。按 A：自己調色。"},
    {"List options", "列表選項"},
    {"Lists the emotes.", "列出表情動作。"},
    {"Local co-op hosts a game of its own.", "本機同屏會另開一個房間。"},
    {"Local co-op starts its own game: stop hosting or leave this game on the Your game page.", "本機同屏要開自己的房間：請先在「你的房間」頁面停止開房或離開。"},
    {"Magic", "魔力"},
    {"Malice for a hit", "命中得惡意"},
    {"Malice for a loss", "損失得惡意"},
    {"Malice spawns", "惡意召喚"},
    {"Mane and tail", "鬃毛和尾巴"},
    {"Map", "地圖"},
    {"Model", "模型"},
    {"More rules", "更多規則"},
    {"Name tags", "名字標籤"},
    {"Name tags, and players and their names on the map.", "名字標籤，以及地圖上的玩家和名字。"},
    {"Navi: Body", "娜薇：身體"},
    {"Navi: Glow", "娜薇：光暈"},
    {"Navi: Wings", "娜薇：翅膀"},
    {"No takes near a Hero", "英雄附近禁止附身"},
    {"Not hosting", "未開房"},
    {"Not in a game without a host.", "沒有房主的房間裡無法使用。"},
    {"Not set", "未設定"},
    {"Not shared: each player's pickups are their own. Applies at your next Host.", "不共享：每位玩家的拾取物各歸各的。下次開房時生效。"},
    {"Noticed any player", "注意到任意玩家"},
    {"Off: a floor switch is held only by your own Link or a block. Applies at your next Host.", "關：地面開關只能由你自己的林克或箱子壓住。下次開房時生效。"},
    {"On: a character for child Link and one for adult Link. The one you pick on the Characters page is for the age you are now; when Link grows up or goes back in time, you become the one picked for that age. The age you are in takes the character shown now on the next frame.", "開：童年和成年林克各用一個角色。在角色頁面選的是當前年齡的角色；長大或回到過去時，換成為那個年齡選的角色。當前年齡下一幀就換成此刻顯示的角色。"},
    {"On: get it ready here, then Start puts it in force for everyone. A Villain is a spirit no enemy sees, who takes over an enemy by touching it and fights the Heroes.", "開：在這裡做好準備，再按開始對所有人生效。反派是敵人看不見的幽魂，碰到敵人即可附身，與英雄作戰。"},
    {"On: the Goron and Zora tunics' hood trims take the Cap trim colour too.", "開：鼓隆和卓拉服裝的兜帽鑲邊也使用帽飾顏色。"},
    {"On: when the connection drops, this game joins the same game again by itself.", "開：連接中斷時，本遊戲自動重新加入原來的房間。"},
    {"On: you let in each player who asks to join (Let in or Refuse on Your game).", "開：每位申請加入的玩家都由你放行（在「你的房間」裡選放行或拒絕）。"},
    {"One monitor each", "每人一台顯示器"},
    {"One monitor each (full screen or window per player). Used when you press Start or Place the windows.", "每人一台顯示器（每位玩家全屏或窗口）。按「開始」或「擺放窗口」時使用。"},
    {"Only that player reads it. A number, or the start of a name.", "只有對方能看到。輸入編號或名字開頭。"},
    {"Only the host changes this; it shows what the host chose.", "只有房主能更改；這裡顯示房主的選擇。"},
    {"Other players in a custom model you have installed too show as that model. Off: they show as Link. From the next start.", "裝了同一自訂模型的其他玩家顯示為該模型。關：顯示為林克。下次啟動時生效。"},
    {"Pastes the invite code or address your friend sent you and joins their game.", "貼上朋友發來的邀請碼或地址並加入對方房間。"},
    {"Picks your side when Heroes vs Villains is on. A Villain takes over enemies.", "開啟英雄對反派時選擇你的陣營。反派會附身敵人。"},
    {"Picture", "畫面"},
    {"Players pick", "玩家自選"},
    {"Port, addresses for your network or a VPN, an answer code, the relay.", "連接埠、本地網路或 VPN 地址、應答碼、中轉。"},
    {"Press T to chat; Enter sends, Esc closes. Another key: Settings, You, Chat key.", "按 T 聊天；Enter 發送，Esc 關閉。換按鍵：設定、你的角色、聊天鍵。"},
    {"Press the left stick in to leave an enemy or hop to the next Hero. Hold it: the nearest Hero.", "按下左搖桿可離開敵人或跳到下一位英雄。長按：最近的英雄。"},
    {"Protect weak Heroes", "保護虛弱的英雄"},
    {"Proximity voice chat, the microphone and the voice mode.", "近距離語音、麥克風和語音模式。"},
    {"Puts the invite code on the clipboard. Send it in DMs only (it holds your internet address).", "把邀請碼複製到剪貼板。只在私信裡發送（裡面含有你的網路地址）。"},
    {"Puts your Link at the nearest entrance of this place. No loading.", "把你的林克放到本區域最近的入口。無需讀取畫面。"},
    {"Quarters (one monitor)", "四分屏（單顯示器）"},
    {"Quarters (one monitor). Used when you press Start or Place the windows.", "四分屏（單顯示器）。按「開始」或「擺放窗口」時使用。"},
    {"Race mode", "競速模式"},
    {"Race mode is on: turn it off first (in a race you host, stop hosting too). The two cannot both be on.", "競速模式已開啟：請先關閉（如果你正開著競速房間，還要停止開房）。兩者不能同時開啟。"},
    {"Race mode, Heroes vs Villains and Trial of Courage.", "競速模式、英雄對反派和勇氣試煉。"},
    {"Ready to start", "可以開始"},
    {"Respawn grace", "重生保護"},
    {"Respawn time", "重生時間"},
    {"Restart to wear it", "重啟後換上"},
    {"Resync", "重新同步"},
    {"Round score", "本局得分"},
    {"Rules", "規則"},
    {"Saddle", "馬鞍"},
    {"Says the Heroes vs Villains round: the time left, or who won.", "報告英雄對反派的本局情況：剩餘時間或勝方。"},
    {"Says the difficulty: enemies' life, their damage and how many there are.", "報告難度：敵人的生命、傷害和數量。"},
    {"Says the down-but-not-out rules: on or off, bleed-out, revive hold, hearts.", "報告倒地待救規則：開關、流血時間、救起按住時間和紅心。"},
    {"Says your Malice as a Villain: how many raises you hold.", "報告你作為反派的惡意值：還能召喚幾次。"},
    {"Says your side in Heroes vs Villains: Hero or Villain.", "報告你在英雄對反派中的陣營：英雄或反派。"},
    {"Sealed room", "封閉房間"},
    {"Sets the rules for the next game you host", "設定你下次開房的規則"},
    {"Shared floor switches", "共享地面開關"},
    {"Shared items", "共享道具"},
    {"Shared monitor (as before)", "共用顯示器（照舊）"},
    {"Shared monitor (as before). Used when you press Start or Place the windows.", "共用顯示器（照舊）。按「開始」或「擺放窗口」時使用。"},
    {"Show Villain names", "顯示反派名字"},
    {"Show others' custom models", "顯示他人的自訂模型"},
    {"Shrines", "神廟"},
    {"Side by side (one monitor)", "左右並排（單顯示器）"},
    {"Side by side (one monitor). Used when you press Start or Place the windows.", "左右並排（單顯示器）。按「開始」或「擺放窗口」時使用。"},
    {"Sides", "陣營"},
    {"Sides, rules, every player's check, and Start for everyone.", "陣營、規則、每位玩家的檢查，以及為所有人開始。"},
    {"Slingshot / Bow", "彈弓 / 弓"},
    {"Sound", "聲音"},
    {"Spirit look", "幽魂外觀"},
    {"Start run", "開始挑戰"},
    {"Start the games", "啟動遊戲"},
    {"Started in co-op: restart to change it.", "連線啟動：重啟後可改。"},
    {"Starter kit", "初始套裝"},
    {"Starting raises", "初始召喚次數"},
    {"Starts a game on this PC and makes a code. Friends paste it in Join a game.", "在本機開房並生成邀請碼。朋友在「加入房間」裡貼上。"},
    {"Sticks / Hammer", "樹枝 / 鐵鎚"},
    {"Takeover warning", "附身預警"},
    {"Takeover wind-up", "附身前搖"},
    {"The cap's trims: young Link's headband and knot, adult Link's hood trims.", "帽子鑲邊：小林克的頭帶和帽結，成年林克的兜帽鑲邊。"},
    {"The colour of your Navi's light. The other players see it on your fairy too.", "娜薇光芒的顏色。其他玩家在你的妖精上也能看到。"},
    {"The controller, keyboard and mouse, and the chat's commands.", "控制器、鍵盤和滑鼠，以及聊天指令。"},
    {"The games hosted on your home network.", "家裡網路上開著的房間。"},
    {"The host only: easy, normal or hard for everyone. Scale on: it grows with the players.", "僅房主：為所有人設定簡單、普通或困難。開啟縮放時隨人數增強。"},
    {"The host only: in boss fights, each earlier down makes a revive take longer.", "僅房主：Boss 戰中，每多倒地一次救起耗時更久。"},
    {"The host only: lets in the player asking to join (first, or by name). Add always: no more asking.", "僅房主：放行申請加入的玩家（第一位，或按名字）。加 always：以後不再詢問。"},
    {"The host only: life 25 to 500, damage 25 to 400, enemies 100 to 300 percent, in steps of 25.", "僅房主：生命 25 到 500、傷害 25 到 400、敵人數量 100 到 300（百分比），步長 25。"},
    {"The host only: on, a player out of hearts goes down and can be revived; off, they die.", "僅房主：開啟後紅心耗盡的玩家會倒地，可以被救起；關閉則直接陣亡。"},
    {"The host only: starts Heroes vs Villains for everyone, or stops it.", "僅房主：為所有人開始或停止英雄對反派。"},
    {"The host only: starts a round for everyone, or ends it with no winner.", "僅房主：為所有人開始一局，或無勝方地結束。"},
    {"The host only: takes that player out for good; Banned players (Lobby) lifts it.", "僅房主：永久移出該玩家；可在大廳的封禁名單裡解除。"},
    {"The host only: turns away the player asking to join. Add always: bans them.", "僅房主：拒絕申請加入的玩家。加 always：直接封禁。"},
    {"The host sets this", "由房主設定"},
    {"The host starts the run.", "由房主開始挑戰。"},
    {"The host's rules for this game, to read.", "本房間房主的規則，僅供查看。"},
    {"The host: nobody hears or reads them. Others: only you, and nobody is told. Add voice or chat.", "房主：沒人聽得到或看得到對方。其他人：只有你，且不會通知任何人。可加 voice 或 chat。"},
    {"The invite code, who is in, the join password, the rules, and Stop hosting.", "邀請碼、在線玩家、加入密碼、規則和停止開房。"},
    {"Who is in, the join password, the rules, and Stop hosting.", "在線玩家、加入密碼、規則和停止開房。"},
    {"The picture's shape in each part of the screen. A game takes it when it starts.", "每塊畫面區域裡的畫面比例。遊戲啟動時應用。"},
    {"The public games on your relay: anyone can join them.", "你的中轉伺服器上的公開房間：任何人都能加入。"},
    {"The relay your next game uses: Settings > Hosting changes it.", "下次開房使用的中轉：在「設定 > 開房」裡更改。"},
    {"The rules of this game, yours to change.", "本房間的規則，由你更改。"},
    {"The server sets this", "由伺服器設定"},
    {"The server sets this.", "由伺服器設定。"},
    {"This game hosts a private game for this PC only, and the other games start beside it: each its own window, controller, colour and name. Each player then loads a save or presses Continue. About 10 GB of RAM a game.", "本遊戲只為本機開一個私人房間，其他遊戲在旁邊啟動：各有自己的窗口、控制器、顏色和名字。然後每位玩家讀檔或按「繼續」。每個遊戲約需 10 GB 內存。"},
    {"This game's rules, set by its server.", "本房間的規則，由伺服器設定。"},
    {"This public game has no host.", "這個公開房間沒有房主。"},
    {"To the nearest entrance here (in a boss fight: your boss room spot). Close the menu to go.", "傳到本區域最近的入口（Boss 戰中：你的 Boss 房位置）。關閉選單後出發。"},
    {"Top and bottom", "上下分屏"},
    {"Top and bottom (one monitor). Used when you press Start or Place the windows.", "上下分屏（單顯示器）。按「開始」或「擺放窗口」時使用。"},
    {"Trial of Courage", "勇氣試煉"},
    {"Two to four games on this PC, one per controller. Pick how many, then Start.", "本機運行兩到四個遊戲，每人一個控制器。選好數量後開始。"},
    {"Type a room or address", "輸入房間名或地址"},
    {"Unlimited", "無限"},
    {"Unstuck", "脫困"},
    {"Vest", "背心"},
    {"Villain lives", "反派命數"},
    {"Villain: left stick", "反派：左搖桿"},
    {"Villains", "反派"},
    {"Villains see Hero names", "反派能看到英雄名字"},
    {"Voice", "語音"},
    {"Wait after leaving", "離開後等待"},
    {"Wait between hops", "兩次跳轉間隔"},
    {"Waiting for the host to let you in", "正在等房主放行"},
    {"Waves of enemies in a sealed arena, with a kit you pick. Your story save is not changed.", "在封閉競技場迎戰一波波敵人，套裝自選。劇情存檔不會改動。"},
    {"What the players share: Gold Skulltulas, floor switches and item pickups.", "玩家之間共享的內容：金色骷髏蜘蛛和地面開關。"},
    {"What your next hosted game uses: players, room name, port, relay, password.", "下次開房使用的內容：人數、房間名、連接埠、中轉、密碼。"},
    {"Who can join, approving joins, and the join password.", "誰能加入、加入審批和加入密碼。"},
    {"Who is in your game: the Lobby tab.", "房間裡有誰：大廳標籤頁。"},
    {"Who you are as adult Link. Left and Right choose.", "成年林克時你的角色。左右鍵選擇。"},
    {"Who you are as child Link. Left and Right choose.", "童年林克時你的角色。左右鍵選擇。"},
    {"Whole world", "整個世界"},
    {"Wings", "翅膀"},
    {"World never pauses", "世界不暫停"},
    {"You are hosting a game. To join a friend's game instead, stop hosting first: Host, then Stop hosting.", "你正在開房。要加入朋友的房間，請先停止開房：「開房」，再選停止開房。"},
    {"You are hosting. To join a friend, stop hosting first: Your game, then Stop hosting.", "你正在開房。要加入朋友，請先停止開房：「你的房間」，再選停止開房。"},
    {"You host now; the server runs elsewhere.", "現在由你當房主。"},
    {"You host this game: who is in, the rules, Auto-rejoin, and Leave the game.", "本房間由你做主：在線玩家、規則、自動重連和離開房間。"},
    {"Your Epona's coat. The other players see it on your horse too.", "你的艾波娜的毛色。其他玩家在你的馬上也能看到。"},
    {"Your Epona's eyes. The other players see them on your horse too.", "你的艾波娜的眼睛。其他玩家在你的馬上也能看到。"},
    {"Your Epona's mane and tail. The other players see it on your horse too.", "你的艾波娜的鬃毛和尾巴。其他玩家在你的馬上也能看到。"},
    {"Your Epona's saddle. The other players see it on your horse too.", "你的艾波娜的馬鞍。其他玩家在你的馬上也能看到。"},
    {"Your Link as a custom model from your coop-models folder, from the next start. Players with the same model installed see it; the others see Link.", "使用 coop-models 文件夾裡的自訂模型，下次啟動時生效。裝了同一模型的玩家能看到；其他人看到林克。"},
    {"Your Link plays a gesture everyone sees. /here: Navi calls out too. Moving stops it.", "你的林克做一個大家都能看到的動作。/here：娜薇也會呼叫。移動即停止。"},
    {"Your Link's leather and boots. The other players see it too.", "你的林克的皮革和靴子。其他玩家也能看到。"},
    {"Your Link's sword, shield and other gear shown or hidden.", "顯示或隱藏林克的劍、盾和其他裝備。"},
    {"Your Link's vest. The other players see it too.", "你的林克的背心。其他玩家也能看到。"},
    {"Your Navi's body, inside her light. The other players see it on your fairy too.", "你的娜薇光芒中的身體。其他玩家在你的妖精上也能看到。"},
    {"Your Navi's wings. The other players see them on your fairy too.", "你的娜薇的翅膀。其他玩家在你的妖精上也能看到。"},
    {"Your friend's game: resync, Auto-rejoin, and Leave the game.", "朋友的房間：重新同步、自動重連和離開房間。"},
    {"Your friend's router blocks the way in: send them this answer code (it is copied already); they paste it on their Your game page (Connection).", "朋友的路由器擋住了連接：把這段應答碼發給對方（已複製）；對方在「你的房間」頁面（連接）貼上。"},
    {"Your name, Link's look, a character by age and the chat key.", "你的名字、林克外觀、按年齡選角色和聊天鍵。"},
    {"Your name, Link's look, players, voice, the chat key, controls and the map.", "你的名字、林克外觀、玩家、語音、聊天鍵、操作和地圖。"},
    {"Your public game's room name: friends find it in Join a game.", "你的公開房間名：朋友在「加入房間」裡能找到。"},
    {"Tunic: Cap trim on hoods", "服裝：兜帽鑲邊用帽飾色"},
    {"Link: Leather and boots", "林克：皮革和靴子"},
    {"Link: Vest", "林克：背心"},
    {"A ban keeps them out under any name.", "封禁後對方換任何名字都進不來。"},
    {"Ban", "封禁"},
    {"Host or join a game", "開房或加入房間"},
    {"Left and Right pick a message; A says it.", "左右鍵選訊息；按 A 發送。"},
    {"Mute their chat", "屏蔽對方聊天"},
    {"Mute their voice", "屏蔽對方語音"},
    {"No messages yet. Say hi!", "還沒有訊息。打個招呼吧！"},
    {"Nobody is banned.", "沒有被封禁的人。"},
    {"Not in a game yet", "尚未進入房間"},
    {"Not in a game yet. Host or Join on the Multiplayer tab.", "尚未進入房間。在「多人」標籤頁開房或加入。"},
    {"Pick a message", "選擇一條訊息"},
    {"Press to type a message for everyone in the game.", "按下後輸入發給房間所有人的訊息。"},
    {"Quick message", "快捷訊息"},
    {"Say something", "說點什麼"},
    {"Send", "發送"},
    {"Somebody asks to join your game: let them in or refuse.", "有人申請加入你的房間：放行或拒絕。"},
    {"Takes them out for good, under any name (Banned players lifts it). Asks first.", "永久移出，換任何名字都不行（封禁名單裡可解除）。會先確認。"},
    {"Takes them out of the game. They can join again. Asks first.", "移出房間。對方可以重新加入。會先確認。"},
    {"The game's chat: read it, say something or send a quick message.", "房間聊天：閱讀、發言或發送快捷訊息。"},
    {"This is you: pick another player to mute them or go to them.", "這是你自己：選擇其他玩家來屏蔽或傳送過去。"},
    {"To ban a player, pick them on Players.", "請在「玩家」頁選人封禁。"},
    {"Up/Down a row, Left/Right a letter, A types it. Y deletes, X capitals, + OK, B cancels.", "上下換行，左右選字母，A 輸入。Y 刪除，X 大寫，+ 確定，B 取消。"},
    {"Who is in the game and where. Pick a player to mute, go to or (host) kick them.", "房間裡有誰、在哪裡。選中玩家可屏蔽、傳送過去或（房主）踢出。"},
    // The Multiplayer and Lobby tabs' one-page helps (help_fit_test.cpp), and the ones coop_pause_menu.cpp joins: a kit's
    // own words, the weekly Trial's arena, and a rule with what this game has now.
    {"Who you banned: kept out of every game you host. Pick one to unban them.", "被你封禁的人：進不了你開的任何房間。選中可解除封禁。"},
    {"Starts a vote to kick them, or adds yours: they leave if most agree in 60 seconds.", "發起投票踢出他，或投上你的一票：60 秒內多數同意，他就離開。"},
    {"Every game you host starts with it on. Change it there, once you host.", "你開的每個房間預設開啟。開房後在那裡更改。"},
    {"For friends in the same house: copies this PC's address to paste in Join a game.", "給同一屋裡的朋友：複製本機地址，讓他們在「加入房間」裡貼上。"},
    {"For friends on a VPN with you (such as Radmin): copies this PC's VPN address.", "給和你連同一 VPN（如 Radmin）的朋友：複製本機的 VPN 地址。"},
    {"Heroes vs Villains never shares pickups.", "英雄對反派從不共享拾取物。"},
    {"Longer boss revives", "Boss 戰救起更久"},
    {"Off: menus, talks and cutscenes stop your world. Applies at your next Host.", "關：選單、對話和過場動畫會暫停你的世界。下次開房時生效。"},
    {"Off: the world is shared, the usual co-op. Applies at your next Host.", "關：共享同一世界，即常規連線。下次開房時生效。"},
    {"On: after a ban, players new to you wait for your OK. Applies at your next Host.", "開：封禁過人之後，沒和你玩過的玩家要等你同意。下次開房時生效。"},
    {"On: each time a player goes down again in a boss fight, their revive takes a quarter longer.", "開：同一玩家在 Boss 戰中每再倒地一次，救起的時間就加長四分之一。"},
    {"On: every third wave a torch is lit far off. Stand by it: a small blessing for all.", "開：每三波會在遠處點燃一支火把。站到旁邊：所有人獲得一個小祝福。"},
    {"On: fights use their changes for a group. Off: they do not. From the next fight.", "開：戰鬥使用為多人做的改動。關：不使用。從下一場戰鬥起生效。"},
    {"On: joining a game again within a day puts you where you left. Off: at the host's start.", "開：一天內再次加入同一房間，回到你離開的位置。關：從房主的起點開始。"},
    {"On: one player on a floor switch holds it for everyone. Applies at your next Host.", "開：一名玩家站在地面開關上，就為所有人壓住。下次開房時生效。"},
    {"On: the world goes on in menus; enemies can hit you there. Applies at your next Host.", "開：打開選單時世界照常運轉，敵人也能打到你。下次開房時生效。"},
    {"On: you see each other, but share no world or items. Applies at your next Host.", "開：能看到彼此，但不共享世界和道具。下次開房時生效。"},
    {"Race mode never shares Gold Skulltulas.", "競速模式從不共享金色骷髏蜘蛛。"},
    {"Race mode never shares floor switches.", "競速模式從不共享地面開關。"},
    {"Race mode never shares item pickups.", "競速模式從不共享拾取物。"},
    {"Saves, then loads a run file with your kit in the arena. Your story save is kept.", "先存檔，再在競技場載入帶套裝的挑戰檔。劇情存檔保持不變。"},
    {"Shared: rupees, hearts, magic and ammo go to everyone. Applies at your next Host.", "共享：盧比、紅心、魔力和彈藥人人都有。下次開房時生效。"},
    {"The life of the enemy you Z-target, as hearts at the top. Only on your screen.", "在畫面上方用紅心顯示你用 Z 注視的敵人的生命。僅在你的畫面顯示。"},
    {"The other players' names over their heads. Only on your screen.", "其他玩家頭頂的名字。僅影響你的畫面。"},
    {"Yours alone. Earned: each feat gives its reward. All open: every reward now.", "只對你有效。需解鎖：每項成就給出它的獎勵。全部開放：現在就有全部獎勵。"},
    {"Your own pick. Your first sword and shield and three hearts, nothing more.", "各自選擇。只有最初的劍、盾和三顆心，別無其他。"},
    {"Your own pick. Spin Burst from the start; sword hits grow with the party's level.", "各自選擇。開局即可使用旋風斬爆發；劍的威力隨隊伍等級提升。"},
    {"Your own pick. A slingshot, a full bag and Stone Seeds; your seeds take more as the party levels up. Adult Link: a bow and Hawkeye Arrows.", "各自選擇。彈弓、裝滿的彈袋和石頭種子；種子威力隨隊伍等級提升。成年林克：弓和鷹眼箭。"},
    {"Your own pick. A small bomb bag, full, and Bomb Bloom; your bombs take more as the party levels up.", "各自選擇。裝滿的小炸彈袋和炸彈花開；炸彈威力隨隊伍等級提升。"},
    {"Your own pick. Deku Sticks and Heartwood Stick; your stick hits take more as the party levels up. Adult Link: the hammer and Titan's Hammer.", "各自選擇。德庫樹枝和心木棒；樹枝威力隨隊伍等級提升。成年林克：鐵鎚和泰坦之鎚。"},
    {"Your own pick. Full magic, Din's Fire and Din's Ember; your magic comes back by itself.", "各自選擇。滿格魔力、迪恩之火和迪恩餘燼；魔力會自動恢復。"},
    {"Same waves for all until Monday: Sealed room. Best wave: your party size.", "到週一為止人人面對同樣的敵人波次：封閉的房間。最佳波次按隊伍人數計。"},
    {"Same waves for all until Monday: Hyrule Field. Best wave: your party size.", "到週一為止人人面對同樣的敵人波次：海拉魯平原。最佳波次按隊伍人數計。"},
    {"Same waves for all until Monday: Ganon's Tower. Best wave: your party size.", "到週一為止人人面對同樣的敵人波次：加儂之塔。最佳波次按隊伍人數計。"},
    {"Race mode never shares Gold Skulltulas. This game: Shared.", "競速模式從不共享金色骷髏蜘蛛。本局：共享。"},
    {"Race mode never shares Gold Skulltulas. This game: Not shared.", "競速模式從不共享金色骷髏蜘蛛。本局：不共享。"},
    {"Race mode never shares Gold Skulltulas. This game: Not shared (race mode).", "競速模式從不共享金色骷髏蜘蛛。本局：不共享（競速模式）。"},
    {"Race mode never shares floor switches. This game: On.", "競速模式從不共享地面開關。本局：開。"},
    {"Race mode never shares floor switches. This game: Off.", "競速模式從不共享地面開關。本局：關。"},
    {"Race mode never shares floor switches. This game: Off (race mode).", "競速模式從不共享地面開關。本局：關（競速模式）。"},
    {"Race mode never shares item pickups. This game: Shared.", "競速模式從不共享拾取物。本局：共享。"},
    {"Race mode never shares item pickups. This game: Not shared.", "競速模式從不共享拾取物。本局：不共享。"},
    {"Race mode never shares item pickups. This game: Not shared (race mode).", "競速模式從不共享拾取物。本局：不共享（競速模式）。"},
    {"Race mode never shares item pickups. This game: Not shared (Heroes vs Villains).", "競速模式從不共享拾取物。本局：不共享（英雄對反派）。"},
    {"Heroes vs Villains never shares pickups. This game: Shared.", "英雄對反派從不共享拾取物。本局：共享。"},
    {"Heroes vs Villains never shares pickups. This game: Not shared.", "英雄對反派從不共享拾取物。本局：不共享。"},
    {"Heroes vs Villains never shares pickups. This game: Not shared (Heroes vs Villains).", "英雄對反派從不共享拾取物。本局：不共享（英雄對反派）。"},
    {"Yours, for the next game you host. This game: On.", "你下次開房時使用的設定。本局：開。"},
    {"Yours, for the next game you host. This game: Off.", "你下次開房時使用的設定。本局：關。"},
    {"Yours, for the next game you host. This game: Off (race mode).", "你下次開房時使用的設定。本局：關（競速模式）。"},
    {"Yours, for the next game you host. This game: Not shared (race mode).", "你下次開房時使用的設定。本局：不共享（競速模式）。"},
    {"Yours, for the next game you host. This game: Not shared (Heroes vs Villains).", "你下次開房時使用的設定。本局：不共享（英雄對反派）。"},
    {"Their older version cannot prove who it is, so a ban cannot be lifted for it.", "他的版本較舊，無法證明身份，所以不能為他解除封禁。"},
    {"Vote to kick", "投票踢出"},
    // The menu's note lines (coop_pause.cpp, coop_pause_menu.cpp; i18n_walk_test).
    {"Your game could not save, so you have not joined. Choose Join again: it asks to join without saving.", "你的遊戲沒能存檔，因此沒有加入。再選一次加入：會詢問是否不存檔加入。"},
    {"The game's autosave is off, so your game was not saved. Save in System, then Join again.", "遊戲的自動存檔已關閉，所以沒有存檔。請在系統選單存檔後再加入。"},
    {"The menu stayed open, so your game could not save. Join again and close the menu.", "選單一直開著，遊戲沒能存檔。請重新加入並關閉選單。"},
    {"Your game could not save. Leave your enemy form, then Join again.", "遊戲沒能存檔。請先解除敵人形態，再加入。"},
    {"Saving your game, then joining. Close the menu.", "正在存檔，然後加入。請關閉選單。"},
    {"Close the menu: your game saves first, then you join.", "請關閉選單：先存檔，然後加入。"},
    {"Your game saved a moment ago: you join in about {} s, keep the menu closed.", "剛剛存過檔：約 {} 秒後加入，請不要打開選單。"},
    {"Your game saved a moment ago: you join in a moment, keep the menu closed.", "剛剛存過檔：馬上加入，請不要打開選單。"},
    {"No game answered at a PC called {}: trying the room {} on your relay.", "叫 {} 的電腦沒有回應：正在試中轉上的房間 {}。"},
    {"this is not a code (letters A-Z and 2-9 in groups of five; paste all of it)", "這不是邀請碼（五個一組的字母 A-Z 和數字 2-9；請完整貼上）"},
    {"a letter of the code is wrong or missing; copy and paste it again", "邀請碼有字元錯誤或缺少；請重新複製貼上"},
    {"the code does not make sense; ask for a new one", "邀請碼無法識別；請讓對方重新給一個"},
    {"the address in the code is not an internet address", "邀請碼裡的地址不是網際網路地址"},
    {"this is an answer code, not an invite code: ask your friend for the code on their Host page", "這是應答碼，不是邀請碼：請向朋友要建立房間頁上的邀請碼"},
    {"the code is from a newer co-op version: close the game, start Squadala again and say yes to the update", "這個邀請碼來自更新版本的連線：請關閉遊戲，重開 Squadala 並同意更新"},
    {"the code is from a newer co-op version: close the game, start start-squadala.sh from a terminal and say yes to the update", "這個邀請碼來自更新版本的連線：請關閉遊戲，在終端機執行 start-squadala.sh 並同意更新"},
    {"Co-op stopped. Back to the title screen and your own saves.", "連線已停止。回到標題畫面和你自己的存檔。"},
    {"Join cancelled.", "已取消加入。"},
    {"Reading this PC's networks: press this again in a moment.", "正在讀取本機網路：稍後再按一次。"},
    {"There is no invite code this time, so no answer code: friends on the same network or a VPN paste your address line instead.", "這次沒有邀請碼，也就沒有應答碼：同一網路或 VPN 的朋友請貼上你的地址行。"},
    {"The code could not be copied: no clipboard tool. Type it into your chat, or install wl-clipboard (Wayland) or xclip (X11).", "無法複製邀請碼：沒有剪貼簿工具。請手動輸入到聊天裡，或安裝 wl-clipboard（Wayland）或 xclip（X11）。"},
    {"Start the game from the kit to choose a model.", "請從連線套件啟動遊戲，才能選擇模型。"},
    {"The model choice could not be saved ({}).", "模型選擇沒能儲存（{}）。"},
    {"Applies at the next start.", "下次啟動時生效。"},
    {"Asked the host for their save again.", "已再次向房主請求存檔。"},
    {"Trial of Courage: close this menu to save, then the title screen.", "勇氣試煉：關閉選單存檔，然後回到標題畫面。"},
    {"Trial of Courage: again.", "勇氣試煉：再來一次。"},
    {"Trial of Courage: back to your story file.", "勇氣試煉：回到你的劇情存檔。"},
    {"Trial of Courage: saving, then the title screen.", "勇氣試煉：正在存檔，然後回到標題畫面。"},
    {"Randomizer settings: the Mods tab (R), OoT Remake Randomizer.", "隨機器設定：在模組頁（R）的 OoT Remake Randomizer。"},
    {"Race: close this menu, then 3, 2, 1.", "競速：關閉選單，然後 3、2、1 開始。"},
    {"Let them in or refuse them: the Lobby tab (L / R), Let in.", "放行或拒絕：大廳頁（L / R）的「放行」。"},
    {"Who is in your game: the Lobby tab (L / R).", "房間裡有誰：看大廳頁（L / R）。"},
    {"That room line has no password after it. Ask the host for the join password, then type the room and the password in Join a game.", "這行房間名後面沒有密碼。請向房主要加入密碼，然後在「加入房間」裡輸入房間名和密碼。"},
    {"Join password: 6 to 128 characters, no spaces. It was not changed.", "加入密碼：6 到 128 個字元，不能有空格。沒有修改。"},
    {"Pick what it is about, or type at least 10 letters, first.", "請先選擇問題類型，或至少輸入 10 個字元。"},
    {"Sending...", "傳送中…"},
    {"Sent (report #{}). Thank you!", "已傳送（回報 #{}）。謝謝！"},
    {"Sent. Thank you!", "已傳送。謝謝！"},
    {"No internet: kept on this PC, sent later.", "沒有網路：已保存在本機，稍後傳送。"},
    {"Kept on this PC: sent at the next start with Squadala.", "已保存在本機：下次啟動 Squadala 時傳送。"},
    {"A test build: kept on this PC, not sent.", "測試版本：已保存在本機，不傳送。"},
    {"Too many reports from this PC: try again later.", "本機傳送的回報太多：請稍後再試。"},
    {"Not sent. Please use collect-logs and /bugreport on Discord.", "沒有傳送。請用 collect-logs，並在 Discord 用 /bugreport。"},
    {"You just sent one: try again in {} min.", "剛傳過一份：{} 分鐘後再試。"},
    {"3 reports this hour: try again in {} min.", "這一小時已傳 3 份：{} 分鐘後再試。"},
    {"The report could not be written on this PC.", "回報沒能寫入本機。"},
    {"Problem report #{} sent. Thank you!", "問題回報 #{} 已傳送。謝謝！"},
    {"Problem report sent. Thank you!", "問題回報已傳送。謝謝！"},
    {"No internet: report kept on this PC.", "沒有網路：回報保存在本機。"},
    {"Problem report kept on this PC.", "問題回報保存在本機。"},
    {"Test build: report kept on this PC.", "測試版本：回報保存在本機。"},
    {"Report not sent: try again later.", "回報沒有傳送：請稍後再試。"},
    {"Report not sent: use /bugreport.", "回報沒有傳送：請用 /bugreport。"},
    {"The report could not be written.", "回報沒能寫入。"},
    {"Answer code taken: connecting your friend...", "已接受應答碼：正在連接朋友…"},
    {"No answer code found in what you copied: copy the whole code from your friend's message.", "複製的內容裡沒有應答碼：請從朋友的訊息裡完整複製。"},
    {"A letter of that answer code is wrong or missing: ask your friend to copy and send it again.", "應答碼有字元錯誤或缺少：請讓朋友重新複製傳送。"},
    {"That is an invite code, not an answer code: copy the code your friend's game shows them.", "這是邀請碼，不是應答碼：請複製朋友遊戲裡顯示的碼。"},
    {"Your friend's co-op is newer than yours: close the game, start Squadala again and say yes to the update.", "朋友的連線版本比你新：請關閉遊戲，重開 Squadala 並同意更新。"},
    {"Your friend's co-op is newer than yours: close the game, start start-squadala.sh from a terminal and say yes to the update.", "朋友的連線版本比你新：請關閉遊戲，在終端機執行 start-squadala.sh 並同意更新。"},
    {"That answer code does not make sense: ask your friend for a new one.", "應答碼無法識別：請讓朋友重新給一個。"},
    {"That answer code was made for another invite code (an old one?): send your friend your code again.", "這個應答碼對應另一個邀請碼（舊的？）：請把邀請碼重新傳給朋友。"},
    {"That answer code is over 10 minutes old (or a PC's clock is wrong): ask your friend to join again and send the new one.", "應答碼超過 10 分鐘了（或某台電腦時間不對）：請讓朋友重新加入並傳新的。"},
    {"That answer code has no internet address: on the same network or VPN, use Same network or VPN.", "應答碼裡沒有網際網路地址：同一網路或 VPN 請用「同一網路或 VPN」。"},
};

std::string Trim(std::string s) {
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) {
        s.erase(s.begin());
    }
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) {
        s.pop_back();
    }
    return s;
}

// The game's folder: the exe's, or the one above it when the exe is in a
// "bin" folder beside image.bin (Longshot's game_module_path, vk_paths.h).
// Longshot v3 keeps language.txt and longshot_options.ini there; v4 has
// neither (its settings are the game's: CoopGameSetting, read first).
std::string GameFolder() {
#ifdef _WIN32
    char exe[MAX_PATH] = {};
    const DWORD n = GetModuleFileNameA(nullptr, exe, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) {
        return {};
    }
    std::string dir(exe, n);
    const std::size_t cut = dir.find_last_of("\\/");
    if (cut == std::string::npos) {
        return {};
    }
    dir.resize(cut);
    const std::size_t up = dir.find_last_of("\\/");
    if (up != std::string::npos && dir.size() - up - 1 == 3 && _strnicmp(dir.c_str() + up + 1, "bin", 3) == 0 &&
        GetFileAttributesA((dir.substr(0, up) + "\\image.bin").c_str()) != INVALID_FILE_ATTRIBUTES) {
        dir.resize(up);
    }
    return dir;
#else
    return {};
#endif
}

// The game's language, which the Menu language row's Auto follows: HOS_LANGUAGE
// when the game was started with it, else on v4 the game's game_language line
// (a language code: longshot-game settings_now.rs line(), row_code; none when
// the player chose none), else (v3) language.txt's first line that is
// not a comment (a UTF-8 mark at its start skipped), else English: the game
// and Longshot's Auto run in en-US then and never ask the system, so the tabs
// match them (longshot-src host/nn_applet.c, gpu/vk/vk_menu_i18n.h
// game_language()). Read once: the game reads it at its start too, and Auto
// keeps that one until a restart.
std::string ReadLanguage() {
    if (const char* env = std::getenv("HOS_LANGUAGE"); env != nullptr && *env != '\0') {
        return Trim(env);
    }
    if (const auto v4 = CoopGameSetting::Line("game_language"); v4 && !Trim(*v4).empty()) {
        return Trim(*v4);
    }
    const std::string folder = GameFolder();
    if (!folder.empty()) {
        std::ifstream file(folder + "\\language.txt");
        std::string line;
        bool first = true;
        while (std::getline(file, line)) {
            if (first && line.rfind("\xEF\xBB\xBF", 0) == 0) {
                line.erase(0, 3);
            }
            first = false;
            const std::string text = Trim(line);
            if (!text.empty() && text.front() != '#') {
                return text;
            }
        }
    }
    return "en";
}

// The Menu language row: on v4 the game's menu_language line, asked at each
// look (the run's value, never settings.toml: design-longshot4-install A3
// (4)); on v3 longshot_options.ini as it was last read: Longshot's menu writes it on
// every change of a row, so a change of Menu language shows here within a
// moment (its write time is looked at a few times a second, the file read
// only when that changed).
struct MenuIni {
    std::mutex mutex;
    std::chrono::steady_clock::time_point checked{};
    std::filesystem::file_time_type written{};
    bool seen = false;
    int value = 0;   // (menu_language=: 0 Auto)
};

int MenuLanguageNow() {
    static MenuIni ini;
    std::lock_guard lock(ini.mutex);
    const auto now = std::chrono::steady_clock::now();
    if (ini.seen && now - ini.checked < std::chrono::milliseconds(250)) {
        return ini.value;
    }
    ini.checked = now;
    ini.seen = true;
    if (const auto line = CoopGameSetting::Fn()) {
        const auto text = CoopGameSetting::LineWith(line, "menu_language");
        if (!text) {
            return ini.value = 0;   // (no line: Auto, the game's default)
        }
        return ini.value = MenuLanguageAfterRead(ini.value, "menu_language=" + *text + "\n", nullptr);
    }
    const std::string folder = GameFolder();
    if (folder.empty()) {
        return ini.value = 0;
    }
    // (the ANSI path GetModuleFileNameA gave, as language.txt's)
    const std::filesystem::path path(folder + "\\longshot_options.ini");
    std::error_code error;
    const auto written = std::filesystem::last_write_time(path, error);
    if (error) {
        return ini.value;   // (no options file yet: Auto; or it is being replaced: the last value)
    }
    if (written == ini.written) {
        return ini.value;
    }
    std::ifstream file(path, std::ios::binary);
    std::ostringstream text;
    text << file.rdbuf();
    bool good = false;
    ini.value = MenuLanguageAfterRead(ini.value, text.str(), &good);
    if (good) {
        ini.written = written;   // (else read again at the next look: Longshot was writing it)
    }
    return ini.value;
}

bool SameCode(std::string_view a, std::string_view b) {   // (pt-br is pt-BR, as Longshot's same_code)
    if (a.size() != b.size()) {
        return false;
    }
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) {
            return false;
        }
    }
    return true;
}

const Entry* Find(const Lang& lang, std::string_view en) {
    for (int i = 0; i < lang.count; ++i) {
        if (en == lang.entries[i].en) {
            return &lang.entries[i];
        }
    }
    return nullptr;
}

// The text of `entry` with every "{}" filled by `middle` (left to right: the
// same middle when there is more than one).
std::string Fill(const char* text, std::string_view middle) {
    std::string out;
    const std::string_view t(text);
    for (std::size_t i = 0; i < t.size();) {
        if (t[i] == '{' && i + 1 < t.size() && t[i + 1] == '}') {
            out += middle;
            i += 2;
        } else {
            out += t[i];
            ++i;
        }
    }
    return out;
}

}  // namespace


// ---------------------------------------------------------------------------
// The place names. They are not the tab's words but the game's own:
// places.json, which the puppet pack writes from the player's files
// (lichii/hook/coop_hud_places.h), names a scene ("Hyrule Field") and the HUD
// and the lobby draw that name. So they are a table of their own, apart from
// the tab's lines: a name the table does not have stays as the game wrote it,
// and the lines above are still checked to be lines of the module's source,
// which a place name is not.

struct PlaceName {
    const char* en;
    const char* hans;
    const char* hant;
};

constexpr PlaceName kPlaces[] = {
    {"Bottom of the Well", "井底", "井底"},
    {"Death Mountain Crater", "死亡火山口", "死亡火山口"},
    {"Death Mountain Trail", "死亡山道", "死亡山道"},
    {"Dodongo Cavern", "多多哥洞窟", "多多哥洞窟"},
    {"Evil Desert Colossus", "邪恶沙漠巨像", "邪惡沙漠巨像"},
    {"Fire Temple", "火之神殿", "火之神殿"},
    {"Forest Temple", "森之神殿", "森之神殿"},
    {"Ganondorf's Castle", "加农多夫城堡", "加農多夫城堡"},
    {"Gerudo Fortress", "格鲁德要塞", "格魯德要塞"},
    {"Gerudo Proving Grounds", "格鲁德试炼场", "格魯德試煉場"},
    {"Gerudo Valley", "格鲁德峡谷", "格魯德峽谷"},
    {"Goron City", "哥隆城", "哥隆城"},
    {"Graveyard", "墓地", "墓地"},
    {"Great Deku Tree", "德库大树", "德庫大樹"},
    {"Hall of Fallen Foes", "阵亡敌人之间", "陣亡敵人之間"},
    {"Hyrule Castle", "海拉鲁城堡", "海拉魯城堡"},
    {"Hyrule Castle Town", "海拉鲁城下町", "海拉魯城下町"},
    {"Hyrule Field", "海拉鲁平原", "海拉魯平原"},
    {"Ice Cavern", "冰之洞窟", "冰之洞窟"},
    {"Ingo Ranch", "英戈牧场", "英戈牧場"},
    {"Inside Ganondorf's Castle", "加农多夫城堡内部", "加農多夫城堡內部"},
    {"Kakariko Village", "卡卡利科村", "卡卡利科村"},
    {"Kokiri Forest", "科吉里森林", "科吉里森林"},
    {"Lake Hylia", "海利亚湖", "海利亞湖"},
    {"Lon Lon Ranch", "隆隆牧场", "隆隆牧場"},
    {"Lord Jabu-Jabu's Belly", "加布加布大人腹中", "加布加布大人腹中"},
    {"Lost Woods", "迷途森林", "迷途森林"},
    {"Mirage Desert", "蜃景沙漠", "蜃景沙漠"},
    {"Sacred Grove", "圣地之林", "聖地之林"},
    {"Shadow Temple", "暗之神殿", "暗之神殿"},
    {"Spirit Temple", "魂之神殿", "魂之神殿"},
    {"Temple of Time", "时之神殿", "時之神殿"},
    {"Water Temple", "水之神殿", "水之神殿"},
    {"Zora Domain", "佐拉领地", "佐拉領地"},
    {"Zora Fountain", "佐拉泉", "佐拉泉"},
    {"Zora River", "佐拉河", "佐拉河"},
};

const Lang kLangs[] = {
    {"en", "English", nullptr, 0},
    {"zh-Hans", "简体中文", kzh_Hans, int(sizeof kzh_Hans / sizeof kzh_Hans[0])},
    {"zh-Hant", "繁體中文", kzh_Hant, int(sizeof kzh_Hant / sizeof kzh_Hant[0])},
};
const int kLangCount = int(sizeof kLangs / sizeof kLangs[0]);

const Lang* ForCode(std::string_view code) {
    // The code itself, else its first part (zh-Hans-CN: zh-Hans; as the
    // menu's Auto does it), any case. English and unknown codes: nullptr.
    for (int pass = 0; pass < 2; ++pass) {
        for (int i = 0; i < kLangCount; ++i) {
            const std::string_view entry = kLangs[i].code;
            if (SameCode(code, entry) ||
                (pass == 1 && code.size() > entry.size() && code[entry.size()] == '-' &&
                 SameCode(code.substr(0, entry.size()), entry))) {
                return kLangs[i].entries != nullptr ? &kLangs[i] : nullptr;
            }
        }
    }
    // Chinese named by its region, with no script in the code ("zh-CN",
    // "zh-TW", "zh-HK", as a language.txt may have it): the script
    // is what the tables are apart by, so the regions stand for them here.
    // Simplified: the mainland, Singapore and Malaysia; traditional: Taiwan,
    // Hong Kong and Macau. Any other "zh-..." is taken as Simplified; other
    // languages' regions ("en-US", "pt-BR", "es-419") are not Chinese.
    if (code.size() > 3 && code[2] == '-' && SameCode(code.substr(0, 2), "zh")) {
        const std::string_view region = code.substr(3);
        const bool traditional = SameCode(region, "TW") || SameCode(region, "HK") || SameCode(region, "MO") ||
                                 SameCode(region, "Hant");
        return ForCode(traditional ? "zh-Hant" : "zh-Hans");
    }
    return nullptr;
}

int MenuLanguageSetting(std::string_view ini) {
    int value = -1;
    std::size_t at = 0;
    while (at < ini.size()) {
        std::size_t end = ini.find('\n', at);
        if (end == std::string_view::npos) {
            break;   // (a last line with no line end: cut while Longshot writes it, "menu_language=1" of 13)
        }
        std::string_view line = ini.substr(at, end - at);
        at = end + 1;
        constexpr std::string_view kKey = "menu_language=";
        if (line.substr(0, kKey.size()) != kKey) {
            continue;
        }
        line.remove_prefix(kKey.size());
        int n = 0;
        std::size_t digits = 0;
        while (digits < line.size() && digits < 4 && std::isdigit(static_cast<unsigned char>(line[digits]))) {
            n = n * 10 + (line[digits] - '0');
            ++digits;
        }
        value = digits > 0 ? n : -1;   // (the last line wins, as Longshot's own reader)
    }
    return value;
}

int MenuLanguageAfterRead(int last, std::string_view ini, bool* good) {
    // Longshot writes the whole file again on each change (fopen "w"): read
    // in between, it is empty or cut short. Such a read keeps the last value.
    const int value = MenuLanguageSetting(ini);
    if (good != nullptr) {
        *good = value >= 0;
    }
    return value >= 0 ? value : last;
}

const char* MenuLanguageCode(int setting) {
    // Longshot's menu_i18n.h kLangs in order (rc.3 0c74253d, same on rc.4 53f96d78; check again at
    // each re-pin): the Menu language row is 0 Auto, then kLangs[setting - 1].
    static constexpr const char* kMenuLangs[] = {"en", "pt-BR", "es-419", "es", "fr", "de", "it",
                                                 "nl", "pl",    "ru",     "ja", "ko", "zh-Hans", "zh-Hant"};
    constexpr int kCount = int(sizeof kMenuLangs / sizeof kMenuLangs[0]);
    if (setting <= 0) {
        return nullptr;   // (Auto: the game's language)
    }
    return setting <= kCount ? kMenuLangs[setting - 1] : "en";   // (a newer Longshot's language: none of ours)
}

namespace {
std::atomic<bool> g_forced_on{false};
std::atomic<const Lang*> g_forced{nullptr};
}  // namespace

void ForceLanguage(const char* code) {
    if (code == nullptr) {
        g_forced_on = false;
        return;
    }
    g_forced = ForCode(code);
    g_forced_on = true;
}

const std::string& GameLanguage() {
    static const std::string code = ReadLanguage();   // (read once: the game picks its language at its start)
    return code;
}

const Lang* Current() {
    if (g_forced_on) {
        return g_forced;
    }
    // Longshot's Menu language row picks the table, but our tabs are the game's own panes now (0.11.9 on), drawn with
    // the font set the game loaded for ITS language, not Longshot's ImGui fonts: a table that set has no letters for
    // shows English (row 139, ui-fit-139-2: menu_language 13 on an English game drew boxes).
    const std::string& game_code = GameLanguage();   // (read once: the game picks its font set at its start)
    if (const char* menu = MenuLanguageCode(MenuLanguageNow())) {
        return Shown(ForCode(menu), game_code);
    }
    static const Lang* const game = Shown(ForCode(game_code), game_code);   // (Auto)
    return game;
}

FontSet FontSetFor(std::string_view game_code) {
    const auto starts = [&](std::string_view code) {
        return game_code.size() >= code.size() && SameCode(game_code.substr(0, code.size()), code) &&
               (game_code.size() == code.size() || game_code[code.size()] == '-' || game_code[code.size()] == '_');
    };
    if (starts("ko")) return FontSet::kKRko;
    if (starts("ru")) return FontSet::kEUru;
    if (starts("zh")) {
        const Lang* t = ForCode(game_code);
        return t != nullptr && std::string_view(t->code) == "zh-Hant" ? FontSet::kTWzh : FontSet::kCNzh;
    }
    return FontSet::kBase;
}

const Lang* Shown(const Lang* menu, std::string_view game_code) {
    if (menu == nullptr) return nullptr;
    // (the set a table's letters need: our tables are the two Chinese ones; a new table names its set here)
    const std::string_view code = menu->code;
    const FontSet needs = code == "zh-Hant" ? FontSet::kTWzh : code == "zh-Hans" ? FontSet::kCNzh : FontSet::kBase;
    return FontSetFor(game_code) == needs ? menu : nullptr;
}

namespace {

// A line the tab builds around a number, a name or a code: the fixed ends,
// what the table's line for it looks like, and whether the middle is itself a
// word of the table ("invite code", "hosting").
struct Shape {
    const char* before;   // the fixed start, as the tab writes it
    const char* after;    // the fixed end
    const char* key;      // the table's line, with {} where the middle goes
    bool words;           // the middle is a word the table has too
};

// Longest ends first: "Loading X's save..." must not be taken for "Getting".
constexpr Shape kShapes[] = {
    {"Your game saved a moment ago: you join in about ", " s, keep the menu closed.", "Your game saved a moment ago: you join in about {} s, keep the menu closed.", false},
    {"The model choice could not be saved (", ").", "The model choice could not be saved ({}).", false},
    {"Sent (report #", "). Thank you!", "Sent (report #{}). Thank you!", false},
    {"You just sent one: try again in ", " min.", "You just sent one: try again in {} min.", false},
    {"3 reports this hour: try again in ", " min.", "3 reports this hour: try again in {} min.", false},
    {"Problem report #", " sent. Thank you!", "Problem report #{} sent. Thank you!", false},
    {"Friends on your ", " paste this line in Join (address and password):",
     "Friends on your {} paste this line in Join (address and password):", true},
    {"Friends on your ", " paste this line in Join (no password needed):",
     "Friends on your {} paste this line in Join (no password needed):", true},
    {"Press ", " in the game to open the chat box; Enter sends, Esc closes. A line that starts with / is a command, "
               "not chat. To use another key: Settings, You, Chat key.",
     "Press {} in the game to open the chat box; Enter sends, Esc closes. A line that starts with / is a command, "
     "not chat. To use another key: Settings, You, Chat key.", false},
    {"Co-op is on: ", " players", "Co-op is on: {} players", false},
    // (another player's character not downloaded: "Player 3 plays ...", coop_char_slots.h)
    {"", " plays a character you have not downloaded, shown as Link (press N at the kit's start to get Snail's NPC characters).",
     "{} plays a character you have not downloaded, shown as Link (press N at the kit's start to get Snail's NPC characters).", false},
    // (the caller writes "Player N": the number in the table's own "玩家 N", as every other Player line)
    {"Player ", " plays a character you have not downloaded, shown as Link (press N at the kit's start to get Snail's NPC characters).",
     "Player {} plays a character you have not downloaded, shown as Link (press N at the kit's start to get Snail's NPC characters).", false},
    {"Hosting: ", " players", "Hosting: {} players", false},
    {"Join ", " again", "Join {} again", false},
    {"No ", " yet.", "No {} yet.", true},
    {"Copied: ", "", "Copied: {}", false},
    {"", " friend(s) joined.", "{} friend(s) joined.", false},
    // The boss room's chat notices (lichii/hook/coop_boss.cpp, #50): "<name> took the blue warp". Before
    // the shapes with an empty end below ("Player {}"), which a name could also fit.
    {"", " took the blue warp", "{} took the blue warp", false},
    {"", " left the boss room", "{} left the boss room", false},
    // design-form-unlock-banner (lichii/hook/coop_form_unlock_notice.h): "<the game's name of the enemy> form
    // unlocked! ..." on the game's banner, the name put in by TrAround. Before " left" (a longer end first).
    {"", " form unlocked! Hold the left stick down to swap.", "{} form unlocked! Hold the left stick down to swap.", false},
    {"", " form unlocked! Child Link can swap to it.", "{} form unlocked! Child Link can swap to it.", false},
    // The chat's join and leave notices (lichii/hook/coop_hook.cpp): "<name> joined" / "<name> left".
    // They had no shape, so the whole line missed the table and stayed English ("Saria left").
    // After " left the boss room": longest end first.
    {"", " joined", "{} joined", false},
    {"", " left", "{} left", false},
    // The chat's own notices with a number or a note (lichii/hook/coop_hook.cpp:
    // "joined as player 2", "server <refusal>"). They are counted lines, not
    // names, so they come after the name forms.
    // A new name (lichii/hook/coop_hook.cpp).
    {"that name is in use here or not allowed: you are still ", "",
     "that name is in use here or not allowed: you are still {}", false},
    {"you are now called ", "", "you are now called {}", false},
    {"joined as player ", "", "joined as player {}", false},
    {"reconnected as player ", "", "reconnected as player {}", false},
    // The note after "server " is the refusal line (it starts "refused: "), and
    // that has its own shape: the middle here is not a word of the table.
    {"server ", "", "server {}", false},
    {"Getting ", "'s save...", "Getting {}'s save...", false},
    {"Loading ", "'s save...", "Loading {}'s save...", false},
    {"Multiplayer: ", "", "Multiplayer: {}", true},
    // The host's save at the title (the AutoLoad lines of before 0.11; SaveWait::Line in coop_title_menu.h now).
    {"", "'s save is not here yet (it still loads by itself if it comes): Continue plays your own save, New Game "
         "starts a new one.",
     "{}'s save is not here yet (it still loads by itself if it comes): Continue plays your own save, New Game "
     "starts a new one.", false},
    {"", "'s game ended before the save came: Continue plays your own save, New Game starts a new one.",
     "{}'s game ended before the save came: Continue plays your own save, New Game starts a new one.", false},
    {"Getting ", "'s save: it loads by itself when it is here...",
     "Getting {}'s save: it loads by itself when it is here...", false},
    // (branch join-continue's lines, 0.11)
    {"", "'s save is not here yet (the chat says Success when it is): Continue plays your own save, New Game "
         "starts a new one.",
     "{}'s save is not here yet (the chat says Success when it is): Continue plays your own save, New Game "
     "starts a new one.", false},
    {"Getting ", "'s save: don't load a save yet...", "Getting {}'s save: don't load a save yet...", false},
    {"", "'s save is in: load any save.", "{}'s save is in: load any save.", false},
    {"", " has no save yet: New Game starts one, Continue plays your own.",
     "{} has no save yet: New Game starts one, Continue plays your own.", false},
    {"Press Continue to play ", "'s save.", "Press Continue to play {}'s save.", false},
    {"Host: ", " (you)",
     "Host: {} (you)", false},
    {"Host: ", "",
     "Host: {}", false},
    {"Player ", " (you)",
     "Player {} (you)", false},
    {"", " (you)",
     "{} (you)", false},
    {"Players: ", "",
     "Players: {}", false},
    {"", " hearts",
     "{} hearts", false},
    {"", " ms",
     "{} ms", false},
    {"", " hearts",
     "{} / {} hearts", false},
    {"", " more players can join",
     "{} more players can join", false},
    {"", " more player can join",
     "{} more player can join", false},
    {"The host muted their ", " for everyone.",
     "The host muted their {} for everyone.", true},
    {"Teleporting to ", ": the chat says how it goes.",
     "Teleporting to {}: the chat says how it goes.", false},
    {"Kicking ", ".",
     "Kicking {}.", false},
    {"Banning ", ".",
     "Banning {}.", false},
    {"Player ", ". Press to see what you can do.",
     "Player {}. Press to see what you can do.", false},
    {"Player ", ". Press to see yourself.",
     "Player {}. Press to see yourself.", false},
    {"Restart needed: ", "",
     "Restart needed: {}", false},
    {"No mods in ", ". Put each mod in its own folder there.",
     "No mods in {}. Put each mod in its own folder there.", false},
    {"Randomizer: ", "",
     "Randomizer: {}", false},
    {"Co-op: ", "",
     "Co-op: {}", false},
    {"Player ", "",
     "Player {}", false},
    {"Room: ", "", "Room: {}", false},
    {"Copy room: ", "", "Copy room: {}", false},
    {"Players (", ")", "Players ({})", false},
    {"Let in ", "", "Let in {}", false},
    {"Teleport to ", "", "Teleport to {}", false},
    {"Kick ", "", "Kick {}", false},
    {"A again: kick ", "", "A again: kick {}", false},
    {"A again: ban ", "", "A again: ban {}", false},
    {"Refuse ", "", "Refuse {}", false},
    {"+", " more ask", "+{} more ask", false},
    {"+", " more asks", "+{} more asks", false},
    {"Letting in ", ".", "Letting in {}.", false},
    {"Refusing ", ".", "Refusing {}.", false},
    {"", " seconds", "{} seconds", false},
    {"", " second", "{} second", false},
    {"", " players", "{} players", false},
    {"", " ask to join", "{} ask to join", false},
    {"", "  This network", "{}  This network", false},
    {"", "  Public", "{}  Public", false},
    {"", "  Public, password", "{}  Public, password", false},
    {"", "  Steam friend", "{}  Steam friend", false},
    {"Join ", "", "Join {}", false},
    {"Joined ", "", "Joined {}", false},
    {"With ", "", "With {}", false},
    {"Password: ", "", "Password: {}", false},
    {"teleport: ", " is busy (loading, a cutscene, a talk or in the air); try again soon", "teleport: {} is busy (loading, a cutscene, a talk or in the air); try again soon", false},
    {"teleport: ", " said no", "teleport: {} said no", false},
    {"teleport: ", " is in a boss fight; no teleport there", "teleport: {} is in a boss fight; no teleport there", false},
    {"teleport: ", " is not in the game", "teleport: {} is not in the game", false},
    {"With ", " players", "With {} players", false},
    {"With ", " player", "With {} player", false},
    {"Co-op: ", " player", "Co-op: {} player", false},
    {"Co-op: ", " players", "Co-op: {} players", false},
    // (0.11.8's screens, PR #308)
    {"Hosting: ", "", "Hosting: {}", true},   // ("Hosting: just you"; "Hosting: 3 players" is the shape above)
    {"Start the game again to finish: ", "", "Start the game again to finish: {}", true},
    {"No PC called ", " was found. To join a room by its name, set a relay first: Co-op Settings, Relay. Or type the host's IP address.",
     "No PC called {} was found. To join a room by its name, set a relay first: Co-op Settings, Relay. Or type the host's IP address.", false},
    {"Room ", ": friends type it in Join a game (IP address), with your join password.",
     "Room {}: friends type it in Join a game (IP address), with your join password.", false},
    {"Turns ", " away. They can ask again.",
     "Turns {} away. They can ask again.", false},
    {"", " asks to join your game. Lets them in.",
     "{} asks to join your game. Lets them in.", false},
    {"", " asks to join your game.", "{} asks to join your game.", false},
    {"", " asks to join. Open the menu (-) to answer.", "{} asks to join. Open the menu (-) to answer.", false},
    {"", " asks to join.", "{} asks to join.", false},
    {"The host has not answered yet (", ").", "The host has not answered yet ({}).", false},
    {"", " asks for a password", "{} asks for a password", false},
    {"Your name is in use in that game: joined with", " after it.",
     "Your name is in use in that game: joined with{} after it.", false},
    {"Forward UDP ", " to this PC",
     "Forward UDP {} to this PC", false},
    {"Room or IP: ", "",
     "Room or IP: {}", false},
    {"Again: kick ", "",
     "Again: kick {}", false},
    {"Again: ban ", "",
     "Again: ban {}", false},
    {"Join (port ", ")",
     "Join (port {})", false},
    {"Pasted: ", " characters.",
     "Pasted: {} characters.", false},
    {"Letter: < ", " >",
     "Letter: < {} >", true},
    {"Could not write ", ".",
     "Could not write {}.", false},
    {"Search: ", "",
     "Search: {}", false},
    {"Show: ", "",
     "Show: {}", true},
    {"Sort: ", "",
     "Sort: {}", true},
    {"The connection keeps dropping (", "). Co-op stopped: choose Join again to retry.",
     "The connection keeps dropping ({}). Co-op stopped: choose Join again to retry.", true},
    {"Turned away: ", "",
     "Turned away: {}", true},
    {"Letting ", " in.",
     "Letting {} in.", false},
    {"", " was turned away.",
     "{} was turned away.", false},
    {"Copied the ", "",
     "Copied the {}", true},
    {"Joining ", "...",
     "Joining {}...", false},
    {"No ", " yet",
     "No {} yet", true},
    {"NG+ ", "",
     "NG+ {}", false},
    {"To: ", "",
     "To: {}", false},
    // (0.11.9, ui-tabs)
    {"Your game: ", " asks",
     "Your game: {} asks", false},
    {"Your game: ", " ask",
     "Your game: {} ask", false},
    {"", " (host)",
     "{} (host)", false},
    {"", " degrees",
     "{} degrees", false},
    {"Left and Right: round the colour wheel, ", " degrees a press (red, yellow, green, cyan, blue, magenta, red).",
     "Left and Right: round the colour wheel, {} degrees a press (red, yellow, green, cyan, blue, magenta, red).", false},
    {"Left and Right: from grey (0%) to the full colour (100%), ", "% a press.",
     "Left and Right: from grey (0%) to the full colour (100%), {}% a press.", false},
    {"Left and Right: from black (0%) to the brightest (100%), ", "% a press.",
     "Left and Right: from black (0%) to the brightest (100%), {}% a press.", false},
};

// The middle of `text` when it fits `shape`; false when it does not.
bool Split(const std::string_view text, const Shape& shape, std::string_view* middle) {
    const std::string_view before = shape.before, after = shape.after;
    if (text.size() < before.size() + after.size()) {
        return false;
    }
    if (text.substr(0, before.size()) != before) {
        return false;
    }
    if (after.empty() ? false : text.substr(text.size() - after.size()) != after) {
        return false;
    }
    *middle = text.substr(before.size(), text.size() - before.size() - after.size());
    return !middle->empty();
}

}  // namespace

std::string Tr(std::string_view en) {
    return Tr(Current(), en);
}


// ---- Ours, on top of the co-op release before this one: lines built from two or more pieces ----
std::string PlaceIn(const Lang* lang, std::string_view en);

struct SplitShape {
    const char* pieces[8];
    int words;    // bit i: part i is a word of the table too (a preset's name, an age)
    int count;    // pieces used
    const char* key;
    int places = 0;   // bit i: part i is a place of the game (a scene: "Hyrule Field"), the rest are names, as they are
};
bool SplitAll(std::string_view text, const SplitShape& shape, std::string_view* parts) {
    if (shape.count < 2 || shape.count > 8) {
        return false;
    }
    const std::string_view first = shape.pieces[0];
    const std::string_view last = shape.pieces[shape.count - 1];
    if (text.size() < first.size() + last.size()) {
        return false;
    }
    if (!first.empty() && text.substr(0, first.size()) != first) {
        return false;
    }
    if (!last.empty() && text.substr(text.size() - last.size()) != last) {
        return false;
    }
    std::size_t at = first.size();
    const std::size_t end = text.size() - last.size();
    for (int i = 1; i < shape.count - 1; ++i) {
        const std::string_view piece = shape.pieces[i];
        const std::size_t found = text.find(piece, at);
        if (found == std::string_view::npos || found >= end) {
            return false;
        }
        parts[i - 1] = text.substr(at, found - at);
        at = found + piece.size();
    }
    parts[shape.count - 2] = text.substr(at, end - at);
    return true;
}

std::string FillAll(const char* text, const std::string_view* parts, int count);

bool CountsLine(const Lang* lang, std::string_view text, std::string& out) {
    static constexpr const char* kWords[] = {"items", "songs", "keys", "maps and compasses",
                                             "heart containers", "tokens", "other things"};
    std::string result;
    std::size_t at = 0;
    bool any = false;
    while (at < text.size()) {
        std::size_t comma = text.find(", ", at);
        if (comma == std::string_view::npos) {
            comma = text.size();
        }
        const std::string_view piece = text.substr(at, comma - at);
        const std::size_t space = piece.find(' ');
        if (space == std::string_view::npos || space == 0) {
            return false;
        }
        for (char c : piece.substr(0, space)) {
            if (c < '0' || c > '9') {
                return false;
            }
        }
        const std::string_view word = piece.substr(space + 1);
        bool known = false;
        for (const char* w : kWords) {
            if (word == w) {
                known = true;
                break;
            }
        }
        if (!known) {
            return false;
        }
        std::string key = "{} ";
        key += std::string(word);
        const Entry* entry = Find(*lang, key);
        if (entry == nullptr) {
            return false;
        }
        const std::string counted(piece.substr(0, space));
        result += any ? Tr(lang, ", ") : std::string();
        result += Fill(entry->text, counted);
        any = true;
        at = comma == text.size() ? text.size() : comma + 2;
    }
    if (!any) {
        return false;
    }
    out = std::move(result);
    return true;
}

namespace {

// A pickup notice (coop/host/src/notify.cpp, Notifier::Take): "<name> <clause>[, <clause>...][<end>]".
// One clause per pickup ("got the map (Deku Tree)", "learned Zelda's Lullaby"); a group of items
// is one clause with its names joined by ", the " ("got the Bombs, the Deku Nuts"); several
// pickups of one kind are clauses joined by ", "; the end is the last pickup's (" - the group has 2").
// Each clause is read by its own start and end, the most specific one that fits: a line read by the
// first start that fits took "got the map (Deku Tree)" for an item called "map (Deku Tree".
struct Clause {
    const char* start;
    const char* end;
    const char* key;   // the table's clause; {} is the data between start and end
    bool words;        // the data is names of the table (items, songs, dungeons)
};
constexpr Clause kClauses[] = {
    {"got the map (", ")", "got the map ({})", true},
    {"got the compass (", ")", "got the compass ({})", true},
    {"got the Boss Key (", ")", "got the Boss Key ({})", true},
    {"found a Small Key (", ")", "found a Small Key ({})", true},
    {"got a Gold Skulltula token (", ")", "got a Gold Skulltula token ({})", false},
    {"got a Heart Container", "", "got a Heart Container", false},
    {"learned ", "", "learned {}", true},
    {"got the ", "", "got the {}", true},
    {"opened a chest", "", "opened a chest", false},
    {"got the heart container for everyone", "", "got the heart container for everyone", false},
};

// The line's end, as notify.cpp writes it; `number` when the end carries a count.
struct End {
    const char* en;
    const char* key;
    bool number;
};
constexpr End kEnds[] = {
    {" - you got one too!", " - you got one too!", false},
    {" - you got them too!", " - you got them too!", false},
    {" - your max health went up", " - your max health went up", false},
    {" - the group has ", " - the group has {}", true},
};

bool StartsWith(std::string_view text, std::string_view start) {
    return text.size() >= start.size() && text.substr(0, start.size()) == start;
}

// The most specific clause `text` is (the longest start and end that fit); nullptr when none.
const Clause* ClauseOf(std::string_view text, std::string_view* data) {
    const Clause* best = nullptr;
    std::size_t best_fixed = 0;
    for (const Clause& c : kClauses) {
        const std::string_view start = c.start, end = c.end;
        if (!StartsWith(text, start) || text.size() < start.size() + end.size() ||
            text.substr(text.size() - end.size()) != end) {
            continue;
        }
        const std::string_view middle = text.substr(start.size(), text.size() - start.size() - end.size());
        const bool has_data = std::string_view(c.key).find("{}") != std::string_view::npos;
        if (has_data == middle.empty()) {
            continue;   // "got a Heart Container" has no data; "got the " needs one
        }
        if (best == nullptr || start.size() + end.size() > best_fixed) {
            best = &c;
            best_fixed = start.size() + end.size();
            *data = middle;
        }
    }
    return best;
}

// A name the notice gives: a player's name as it is; the stand-ins notify.cpp
// writes when it has none ("Someone", "Player 3") in the table's words.
std::string Who(const Lang* lang, std::string_view who) {
    if (who == "Someone" || who == "A player" || (StartsWith(who, "Player ") && who.size() > 7 &&
                             who.find_first_not_of("0123456789", 7) == std::string_view::npos)) {
        return Tr(lang, who);
    }
    return std::string(who);
}

// A word of the line's data (an item, a song, a dungeon) in the table's words, or as it is.
std::string Word(const Lang* lang, std::string_view en) {
    if (const Entry* e = Find(*lang, en)) {
        return e->text;
    }
    return PlaceIn(lang, en);
}

bool PickupLine(const Lang* lang, std::string_view text, std::string& out) {
    // The line's end, and the count it carries.
    const End* end = nullptr;
    std::string_view count;
    std::string_view body = text;
    for (const End& e : kEnds) {
        const std::string_view en = e.en;
        if (e.number) {
            const std::size_t at = body.rfind(en);
            if (at == std::string_view::npos || at + en.size() == body.size() ||
                body.find_first_not_of("0123456789", at + en.size()) != std::string_view::npos) {
                continue;
            }
            count = body.substr(at + en.size());
            body = body.substr(0, at);
        } else {
            if (body.size() <= en.size() || body.substr(body.size() - en.size()) != en) {
                continue;
            }
            body = body.substr(0, body.size() - en.size());
        }
        end = &e;
        break;
    }
    // The name: up to the first " <clause start>".
    std::size_t name_end = std::string_view::npos;
    for (const Clause& c : kClauses) {
        const std::string start = std::string(" ") + c.start;
        const std::size_t at = body.find(start);
        if (at != std::string_view::npos && at > 0 && at < name_end) {
            name_end = at;
        }
    }
    if (name_end == std::string_view::npos) {
        return false;
    }
    const std::string who = Who(lang, body.substr(0, name_end));
    body = body.substr(name_end + 1);
    // The clauses: split at ", " where a clause starts (", the " goes on a group of items).
    std::vector<std::string_view> clauses;
    for (std::size_t from = 0;;) {
        std::size_t cut = std::string_view::npos;
        for (std::size_t at = body.find(", ", from); at != std::string_view::npos; at = body.find(", ", at + 1)) {
            bool starts = false;
            for (const Clause& c : kClauses) {
                starts = starts || StartsWith(body.substr(at + 2), c.start);
            }
            if (starts) {
                cut = at;
                break;
            }
        }
        clauses.push_back(body.substr(from, cut == std::string_view::npos ? cut : cut - from));
        if (cut == std::string_view::npos) {
            break;
        }
        from = cut + 2;
    }
    struct Read {
        const Clause* clause;
        std::string data;
    };
    std::vector<Read> reads;
    for (const std::string_view clause : clauses) {
        std::string_view data;
        const Clause* c = ClauseOf(clause, &data);
        if (c == nullptr) {
            return false;   // not a pickup notice, or one this table cannot read: as it is
        }
        std::string said(data);
        if (c->words) {
            // each name in the table's words; a group of items joined the table's way
            said.clear();
            for (std::size_t from = 0;;) {
                const std::size_t at = data.find(", the ", from);
                if (from != 0) {
                    said += Tr(lang, ", the ");
                }
                said += Word(lang, data.substr(from, at == std::string_view::npos ? at : at - from));
                if (at == std::string_view::npos) {
                    break;
                }
                from = at + 6;
            }
        }
        reads.push_back({c, std::move(said)});
    }
    // One clause: the whole line's own sentence, when the table has it.
    if (reads.size() == 1) {
        const std::string key = std::string("{} ") + reads[0].clause->key + (end != nullptr ? end->key : "");
        if (const Entry* e = Find(*lang, key)) {
            std::string_view parts[3];
            int n = 0;
            parts[n++] = who;
            if (std::string_view(reads[0].clause->key).find("{}") != std::string_view::npos) {
                parts[n++] = reads[0].data;
            }
            if (end != nullptr && end->number) {
                parts[n++] = count;
            }
            out = FillAll(e->text, parts, n);
            return true;
        }
    }
    // Several (or a sentence the table lacks): the name, each clause, then the end.
    std::string line = who + " ";
    for (std::size_t i = 0; i < reads.size(); ++i) {
        const Entry* e = Find(*lang, reads[i].clause->key);
        if (e == nullptr) {
            return false;
        }
        if (i != 0) {
            line += Tr(lang, ", ");
        }
        line += Fill(e->text, reads[i].data);
    }
    if (end != nullptr) {
        const Entry* e = Find(*lang, end->key);
        if (e == nullptr) {
            return false;
        }
        line += Fill(e->text, count);
    }
    out = std::move(line);
    return true;
}

}  // namespace

bool NoticeLine(const Lang* lang, std::string_view text, std::string& out) {
    const auto find = [&](std::string_view key) { return Find(*lang, key); };

    // "Your friend's game turned this one away: <reason>."
    {
        const std::string_view before = "Your friend's game turned this one away: ";
        const std::string_view after = ".";
        if (text.size() > before.size() + after.size() && text.substr(0, before.size()) == before &&
            text.substr(text.size() - after.size()) == after) {
            const std::string reason(text.substr(before.size(), text.size() - before.size() - after.size()));
            if (const Entry* e = find("Your friend's game turned this one away: {}")) {
                std::string said = reason;
                if (const Entry* r = Find(*lang, reason)) {
                    said = r->text;
                }
                out = Fill(e->text, said);
                return true;
            }
        }
    }

    // "<name> loaded a save - the group follows it (<n> changed)": two data
    {
        const std::string_view a = " loaded a save - the group follows it (";
        const std::string_view b = " changed)";
        const std::size_t i = text.find(a);
        if (i != std::string_view::npos && i > 0 && text.size() >= i + a.size() + b.size() &&
            text.substr(text.size() - b.size()) == b) {
            const std::string who = Who(lang, text.substr(0, i));
            const std::string count(text.substr(i + a.size(), text.size() - i - a.size() - b.size()));
            if (const Entry* e = find("{} loaded a save - the group follows it ({} changed)")) {
                std::string said = count;
                if (std::string counts; CountsLine(lang, count, counts)) {
                    said = counts;   // "3 items" in the table's words
                }
                const std::string_view parts_in[2] = {who, said};
                out = FillAll(e->text, parts_in, 2);
                return true;
            }
        }
    }
    return PickupLine(lang, text, out);
}

std::string FillAll(const char* text, const std::string_view* parts, int count) {
    std::string out;
    int used = 0;
    const std::string_view t(text);
    for (std::size_t i = 0; i < t.size();) {
        if (t[i] == '{' && i + 1 < t.size() && t[i + 1] == '}') {
            if (used < count) {
                out += parts[used++];
            }
            i += 2;
        } else {
            out += t[i];
            ++i;
        }
    }
    return out;
}

constexpr SplitShape kSplitShapes[] = {
    {{"No game answered at a PC called ", ": trying the room ", " on your relay."}, 0, 3, "No game answered at a PC called {}: trying the room {} on your relay.", 0},
    // another player's new name (coop_hook.cpp)
    {{"", " is now called ", ""}, 0, 3, "{} is now called {}", 0},
    // a Heroes vs Villains Place (a scene of the game) this save has not entered
    {{"", " is not yet entered on this save: pick another Place."}, 0, 2, "{} is not yet entered on this save: pick another Place.", 1},
    // the host's difficulty notice (coop_difficulty.cpp Describe): numbers, plus the preset or the player count
    {{"Difficulty: ", " (", " players): life ", "%, damage ", "%, enemies ", "%; bosses: life ", "%, damage ", "%"}, 1, 8, "Difficulty: {} ({} players): life {}%, damage {}%, enemies {}%; bosses: life {}%, damage {}%", 0},
    {{"Difficulty: ", " (", " player): life ", "%, damage ", "%, enemies ", "%; bosses: life ", "%, damage ", "%"}, 1, 8, "Difficulty: {} ({} player): life {}%, damage {}%, enemies {}%; bosses: life {}%, damage {}%", 0},
    {{"Enemy life ", "%, damage ", "%, number ", "%. Boss life ", "%, damage ", "%."}, 0, 6, "Enemy life {}%, damage {}%, number {}%. Boss life {}%, damage {}%.", 0},
    {{"Difficulty: ", ", ", " players: life ", "%, damage ", "%, enemies ", "%"}, 1, 6, "Difficulty: {}, {} players: life {}%, damage {}%, enemies {}%", 0},
    {{"Difficulty: ", ", ", " player: life ", "%, damage ", "%, enemies ", "%"}, 1, 6, "Difficulty: {}, {} player: life {}%, damage {}%, enemies {}%", 0},
    {{"Bosses: life ", "%, damage ", "%"}, 0, 3, "Bosses: life {}%, damage {}%", 0},
    {{"Difficulty: ", ": life ", "%, damage ", "%, enemies ", "%"}, 1, 5, "Difficulty: {}: life {}%, damage {}%, enemies {}%", 0},
    // /teleport's lines (coop_teleport.cpp)
    {{"teleport: going to ", " in ", ""}, 0, 3, "teleport: going to {} in {}", 2},
    {{"teleport: ", " has gone on to ", "; you are where they were. Type /teleport again to follow", ""}, 0, 3, "teleport: {} has gone on to {}; you are where they were. Type /teleport again to follow", 2},
    {{"teleport: ", " is in ", ", a place for ", " Link; yours is ", "", ""}, 12, 5, "teleport: {} is in {}, a place for {} Link; yours is {}", 2},
    {{"teleport: ", " is in ", " now: not moved there", ""}, 0, 3, "teleport: {} is in {} now: not moved there", 2},
    {{"teleport: ", " is ", " Link and you are ", ": no teleport to another age's Link", ""}, 6, 4, "teleport: {} is {} Link and you are {}: no teleport to another age's Link", 0},
    {{"teleport: ", " is busy now; you are where they were", ""}, 0, 2, "teleport: {} is busy now; you are where they were", 0},
    {{"teleport: no answer from ", "; you are where they were", ""}, 0, 2, "teleport: no answer from {}; you are where they were", 0},
    {{"teleport: no answer from ", " (an older build, or their game is busy)", ""}, 0, 2, "teleport: no answer from {} (an older build, or their game is busy)", 0},
    {{"teleport: ", " is in a dungeon: you may need its items to get on from there", ""}, 0, 2, "teleport: {} is in a dungeon: you may need its items to get on from there", 0},
    {{"teleport: ", " is in ", ", a place /teleport cannot load (no start point known there)", ""}, 0, 3, "teleport: {} is in {}, a place /teleport cannot load (no start point known there)", 2},
    {{"teleport: stopped: you left ", ""}, 0, 2, "teleport: stopped: you left {}", 1},
    {{"teleport: stopped: ", " left", ""}, 0, 2, "teleport: stopped: {} left", 0},
    {{"teleport: ", " is coming to you", ""}, 0, 2, "teleport: {} is coming to you", 0},
    {{"teleport: asking ", " where they are", ""}, 0, 2, "teleport: asking {} where they are", 0},
    {{"teleport: next to ", ""}, 0, 2, "teleport: next to {}", 0},
    {{"You kept falling: now beside ", ""}, 0, 2, "You kept falling: now beside {}", 0},
    {{"Unstuck is ready again in ", " s"}, 0, 2, "Unstuck is ready again in {} s", 0},
    // the group's sync lines (coop/host/src/notify.cpp): its counts ("2 items, 1 songs") each in the table's words
    {{"Synced with the group: ", ""}, 0, 2, "Synced with the group: {}", 0},
    {{"...and ", " more from the group", ""}, 0, 2, "...and {} more from the group", 0},
    // the lobby's and the mods' notes
    {{"", ": not connected", ""}, 0, 2, "{}: not connected", 0},
    {{"", ": only the host can do that", ""}, 0, 2, "{}: only the host can do that", 0},
    {{"", ": could not be sent", ""}, 0, 2, "{}: could not be sent", 0},
    // the reason is a line of the table too (coop/net/src/client.cpp's full sentences)
    {{"refused: ", ""}, 1, 2, "refused: {}", 0},
    {{"Mods: yours differ from the host's (", "): see the Mods tab", ""}, 0, 2, "Mods: yours differ from the host's ({}): see the Mods tab", 0},
    {{"Mods: player ", " (", ") has ", " mods unlike yours", ""}, 0, 4, "Mods: player {} ({}) has {} mods unlike yours", 0},
    {{"Mods: player ", " has ", " mods unlike yours", ""}, 0, 3, "Mods: player {} has {} mods unlike yours", 0},
    {{"Mods: player ", " has ", " mod unlike yours", ""}, 0, 3, "Mods: player {} has {} mod unlike yours", 0},
    {{"Mods: player ", " (", ") has ", " mod unlike yours", ""}, 0, 4, "Mods: player {} ({}) has {} mod unlike yours", 0},
    // New Game+'s help while unlocked (coop_pause_menu.cpp): the hearts kept, then the level now.
    {{"Start a new file with this on: you keep your ", " hearts, and enemies and bosses get 50% more life and 25% more damage for each level (up to NG+ ", " now). In a game you host your level counts for everyone. Off: the game as it is.", "", "", "", ""}, 0, 4, "Start a new file with this on: you keep your {} hearts, and enemies and bosses get 50% more life and 25% more damage for each level (up to NG+ {} now). In a game you host your level counts for everyone. Off: the game as it is.", 0},
    {{"Let in ", " (+", ")"}, 0, 3, "Let in {} (+{})", 0},
    {{"", " and ", " more ask to join. Open the menu (-) to answer."}, 0, 3, "{} and {} more ask to join. Open the menu (-) to answer.", 0},
    {{"", " and ", " more ask to join."}, 0, 3, "{} and {} more ask to join.", 0},
    {{"More players (", "/", ")"}, 0, 3, "More players ({}/{})", 0},
    {{"Local games (", ")"}, 0, 2, "Local games ({})", 0},
    {{"Online games (", ")"}, 0, 2, "Online games ({})", 0},
    {{"Next page (", "/", ")"}, 0, 3, "Next page ({}/{})", 0},
    {{"teleport: ", " refused (reason ", ")"}, 0, 3, "teleport: {} refused (reason {})", 0},
    {{"The text was longer than this setting takes (", "): the end was left out."}, 0, 2, "The text was longer than this setting takes ({}): the end was left out.", 0},
    {{"That text is longer than this setting takes (", "): nothing was changed."}, 0, 2, "That text is longer than this setting takes ({}): nothing was changed.", 0},
    {{"New Game+ ", ": start a new file to play it (your hearts carry over)."}, 0, 2, "New Game+ {}: start a new file to play it (your hearts carry over).", 0},
    {{"Left and Right: less or more of it, ", " a press (0 to 255)."}, 0, 2, "Left and Right: less or more of it, {} a press (0 to 255).", 0},
    // (0.11.8's screens, PR #308)
    {{"Public games (", ")"}, 0, 2, "Public games ({})", 0},
    {{"This network (", ")"}, 0, 2, "This network ({})", 0},
    // (0.11.9, ui-tabs)
    {{"", " (page ", " of ", ")"}, 1, 4, "{} (page {} of {})", 0},
    // (row 264: every game list's page line, coop_list_pages.h; the game's ZL and ZR letters around it are added after)
    {{"Page ", "/", ""}, 0, 3, "Page {}/{}", 0},
    {{"Start a new file with this on: you keep your ", " hearts, and enemies and bosses get 50% more life and 25% more damage for each level (up to NG+ ", " now). Here the host's level counts, not yours. Off: the game as it is.", "", "", "", ""}, 0, 4, "Start a new file with this on: you keep your {} hearts, and enemies and bosses get 50% more life and 25% more damage for each level (up to NG+ {} now). Here the host's level counts, not yours. Off: the game as it is.", 0},
    {{"Start a new file with this on: you keep your ", " hearts, and enemies and bosses get 50% more life and 25% more damage for each level (up to NG+ ", " now). This server has no host: your level does not count here. Off: the game as it is.", "", "", "", ""}, 0, 4, "Start a new file with this on: you keep your {} hearts, and enemies and bosses get 50% more life and 25% more damage for each level (up to NG+ {} now). This server has no host: your level does not count here. Off: the game as it is.", 0},
    // ("1 of 4": two numbers only, see the split loop)
    {{"", " of ", ""}, 0, 3, "{} of {}", 0},
    // (a page's header: the page's name and, when its rows take more than one
    // page, "  < 1 of 3 >"; the name is the table's word, the two numbers as
    // they are)
    {{"", "  < ", " of ", " >"}, 1, 4, "{}  < {} of {} >", 0},
    // (the Mods tab's typing hint: what was typed, in characters and in bytes)
    {{"", " characters (", " of ", " bytes)"}, 0, 4, "{} characters ({} of {} bytes)", 0},
};
std::string PlaceIn(const Lang* lang, std::string_view en) {
    if (lang == nullptr || lang->entries == nullptr) {
        return std::string(en);
    }
    const bool traditional = std::string_view(lang->code) == "zh-Hant";
    for (const PlaceName& p : kPlaces) {
        if (en == p.en) {
            return traditional ? p.hant : p.hans;
        }
    }
    return std::string(en);
}


// A line of a name and an end ("Saria left"): the bare ends are the shortest
// shapes there are, so a line whose own form starts before them is never
// theirs. The teleport's "<name> left" (coop_teleport.cpp: "teleport: stopped:
// <name> left") reads as one if these are tried first: it was translated as
// "传送：已停下：Saria 离开了" with the name as the middle.
bool NamedLine(const std::string_view text) {
    // Every notice the tab writes as "<name> ..." is a name the game's own
    // players have: a name never holds a colon, and every line that only looks
    // like one has its own fixed start.
    constexpr std::string_view kNotNames[] = {
        "teleport: ", "lobby: ", "Mods: ", "refused: ", "Difficulty: ", "Bosses: ", "Your friend's game turned this one away: ",
        "Co-op is on: ", "Hosting: ", "Join ", "Copied: ", "Getting ", "Loading ", "Multiplayer: ", "Press ",
        "Friends on your ", "No ", "server ", "and ", "room ", "pack ", "chat ", "game ", "the ",
    };
    for (const std::string_view p : kNotNames) {
        if (text.starts_with(p)) {
            return false;
        }
    }
    return true;
}

std::string Tr(const Lang* lang, std::string_view en) {
    if (lang == nullptr || lang->entries == nullptr) {
        return std::string(en);
    }
    if (const Entry* entry = Find(*lang, en)) {
        return entry->text;
    }
    // A guest's Start on the Heroes vs Villains page: the refusal joined to the server's first failing check, which is
    // a line of its own (a player's name in it): translated by itself.
    if (constexpr std::string_view host = "Only the host starts it. "; en.substr(0, host.size()) == host) {
        if (const Entry* e = Find(*lang, "Only the host starts it. {}")) {
            return Fill(e->text, Tr(lang, en.substr(host.size())));
        }
    }
    // The server's check of another player for that Start (coop/protocol heroes_villains.cpp): "<name>: <what>".
    for (const char* key : {"{}: another co-op release", "{}: checking...", "{}: mods differ from yours (Mods tab says which)",
                            "{}: mods not read yet", "{}: plays another randomizer seed",
                            "{}: puppet pack is older (enemies missing)", "{}: puppet pack is older (no spirit)"}) {
        const std::string_view end = std::string_view(key).substr(2);
        if (en.size() > end.size() && en.substr(en.size() - end.size()) == end) {
            if (const Entry* e = Find(*lang, key)) {
                return Fill(e->text, Who(lang, en.substr(0, en.size() - end.size())));
            }
        }
    }
    // "server <note>": the note is itself a line of the tab (the refusal line,
    // "refused: <reason>", made by this same Tr), so it is translated again and
    // put after the table's "server". The result of that recursion is a line Tr
    // made, not a key: it is not looked up a third time.
    if (en.size() > 7 && en.substr(0, 7) == "server ") {
        const std::string note = Tr(lang, en.substr(7));
        if (const Entry* e = Find(*lang, "server {}")) {
            return std::string(e->text).replace(std::string(e->text).find("{}"), 2, note);
        }
    }
    // A notice of the chat (a pickup, a save the group follows, a refusal) first: its
    // reader takes only a whole line of its own form, while a shape with an empty end
    // ("Player {}") takes any line that starts so ("Player 3 got a Heart Container ...").
    if (std::string notice; NoticeLine(lang, en, notice)) {
        return notice;
    }
    // A line built around a number, a name or a code: the table's shape for it
    // fills in what the tab put there. Its middle, when it is a word of the
    // table too ("invite code", "hosting"), is translated as well.
    //
    // The most specific shape wins: the one with the most fixed text, over both lists.
    // "teleport: stopped: Saria left" is the teleport's line, not "{} left" around a
    // name "teleport: stopped: Saria" (the first shape that fitted used to win, so a
    // short end like " left" took any line that ended in it).
    const Shape* best_shape = nullptr;
    std::string_view middle;
    std::size_t shape_fixed = 0;
    for (const Shape& shape : kShapes) {
        std::string_view m;
        const std::size_t fixed = std::strlen(shape.before) + std::strlen(shape.after);
        // "<name> joined" / "<name> left" (a bare end): only for a line that is a
        // name and that end (NamedLine), never for a line of the tab's own that ends so.
        const bool bare = shape.before[0] == '\0' && (std::string_view(shape.after) == " joined" ||
                                                      std::string_view(shape.after) == " left");
        if (bare && !NamedLine(en)) {
            continue;
        }
        // A number's end ("{} hearts") takes a number only: a row's own words ("Enemy hearts") are not one, and were
        // shown half translated (A390).
        const std::string_view end = shape.after;
        if (shape.before[0] == '\0' && (end == " hearts" || end == " ms" || end == " degrees" || end == " seconds" || end == " second" ||
             end == " players" || end == " ask to join") &&
            Split(en, shape, &m) && m.find_first_not_of("0123456789 ./+-") != std::string_view::npos) {
            continue;
        }
        if (Split(en, shape, &m) && (best_shape == nullptr || fixed > shape_fixed)) {
            best_shape = &shape;
            middle = m;
            shape_fixed = fixed;
        }
    }
    const SplitShape* best_split = nullptr;
    std::string_view parts[7];
    std::size_t split_fixed = 0;
    for (const SplitShape& shape : kSplitShapes) {
        std::string_view p[7];
        if (!SplitAll(en, shape, p)) {
            continue;
        }
        // "{} of {}" takes numbers only: any sentence with " of " in it fits its pieces.
        if (std::string_view(shape.key) == "{} of {}" &&
            (p[0].find_first_not_of("0123456789") != std::string_view::npos ||
             p[1].find_first_not_of("0123456789") != std::string_view::npos)) {
            continue;
        }
        std::size_t fixed = 0;
        for (int i = 0; i < shape.count; ++i) {
            fixed += std::strlen(shape.pieces[i]);
        }
        if (best_split == nullptr || fixed > split_fixed) {
            best_split = &shape;
            std::copy(std::begin(p), std::end(p), std::begin(parts));
            split_fixed = fixed;
        }
    }
    if (best_shape != nullptr && (best_split == nullptr || shape_fixed >= split_fixed)) {
        const Shape& shape = *best_shape;
        std::string_view text = middle;
        std::string kept;
        if (shape.words) {
            if (const Entry* word = Find(*lang, middle)) {
                text = word->text;
            }
        } else {
            // A name (a player's, a room's, a mod's) goes in as it is: only the stand-ins the game writes when it has none
            // ("Someone", "Player 3") are the table's words. Never the name looked up: a player called "Link" or
            // "Hyrule Field" stays so.
            kept = Who(lang, middle);
            text = kept;
        }
        if (const Entry* entry = Find(*lang, shape.key)) {
            return Fill(entry->text, text);
        }
        // (the table knows the ends but not the whole line: the ends in that
        // language, the middle as it is)
        return Tr(lang, shape.before) + std::string(text) + Tr(lang, shape.after);
    }
    if (best_split != nullptr) {
        const SplitShape& shape = *best_split;
        std::string filled[7];
        std::string_view views[7];
        for (int i = 0; i < shape.count - 1; ++i) {
            filled[i] = std::string(parts[i]);
            if ((shape.words & (1 << i)) != 0) {
                filled[i] = Tr(lang, parts[i]);
            } else if ((shape.places & (1 << i)) != 0) {
                filled[i] = PlaceIn(lang, parts[i]);   // a scene the game names ("Hyrule Field")
            } else if (std::string counts; CountsLine(lang, parts[i], counts)) {
                filled[i] = counts;   // "2 items, 1 keys": each count in its own words
            } else {
                filled[i] = Who(lang, parts[i]);   // a name as it is (the stand-ins "Someone", "Player 3" in the table's words)
            }
            views[i] = filled[i];
        }
        if (const Entry* entry = Find(*lang, shape.key)) {
            return FillAll(entry->text, views, shape.count - 1);
        }
        return std::string(en);
    }
    // A place's name the game wrote (places.json): its own table (see below), so a
    // chat line or a label that carries one reads in the same language as the HUD.
    if (const std::string place = PlaceIn(lang, en); place != en) {
        return place;
    }
    return std::string(en);
}


std::string TrAround(std::string_view before, std::string_view text, std::string_view after) {
    std::string probe(before);
    probe += '';   // (a middle no table line, shape or place has)
    probe += after;
    std::string line = Tr(probe);
    const std::size_t at = line.find('');
    if (at == std::string::npos) {
        return std::string(before) + std::string(text) + std::string(after);
    }
    return line.replace(at, 1, text);
}

std::string TrTail(std::string_view before, std::string_view after) {
    constexpr std::string_view kText = "\x02";
    const std::string line = TrAround(before, kText, after);
    const std::size_t at = line.find(kText);
    return at == std::string::npos ? std::string() : line.substr(at + kText.size());
}

// A place's name in the table's language (places.json's English); the name as
// it is when the table has no line for it, and for English.
std::string Place(std::string_view en) {
    const Lang* lang = Current();
    if (lang == nullptr || lang->entries == nullptr) {
        return std::string(en);
    }
    const bool traditional = std::string_view(lang->code) == "zh-Hant";
    for (const PlaceName& p : kPlaces) {
        if (en == p.en) {
            return traditional ? p.hant : p.hans;
        }
    }
    return std::string(en);
}

}  // namespace CoopI18n