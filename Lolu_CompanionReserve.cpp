// SPDX-License-Identifier: GPL-3.0-only
// Transfer/AI reset adapted from Lucius, KEP CharacterExtension.cpp (C) 2025-2026.
// No hook on dismissCharacter or recruit. No background access to game objects.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#define BOOST_ALL_NO_LIB
#define BOOST_FILESYSTEM_NO_LIB
#define BOOST_SYSTEM_NO_LIB
#define BOOST_ERROR_CODE_HEADER_ONLY
#include <algorithm>
#include <set>
#include <map>
#include <sstream>
#include <locale>
#include <vector>
#include <cmath>
#include <windows.h>
#include <stdio.h>
#include <stdarg.h>
#include <string>
#include <boost/math/special_functions/round.hpp>
#include <ogre/OgrePrerequisites.h>
#include <kenshi/Kenshi.h>
#include <core/Functions.h>
#include <Debug.h>
#include <kenshi/Globals.h>
#include <kenshi/LocaleInfo.h>
#include <kenshi/GlobalConstants.h>
#include <kenshi/GameData.h>
#include <kenshi/GameWorld.h>
#include <kenshi/RootObjectFactory.h>
#include <kenshi/Faction.h>
#include <kenshi/FactionRelations.h>
#include <kenshi/Platoon.h>
#include <kenshi/Character.h>
#include <kenshi/PlayerInterface.h>
#include <kenshi/Dialogue.h>
#include <kenshi/SharedKing.h>
#include <kenshi/Town.h>
#include <kenshi/gui/SquadManagementScreen.h>
#include <kenshi/gui/ForgottenGUI.h>
#include <kenshi/gui/MainBarGUI.h>
#include <mygui/MyGUI_Button.h>
#include <mygui/MyGUI_Delegate.h>
#include <kenshi/CharStats.h>
#include <kenshi/StateBroadcastData.h>
#include <kenshi/AI/AI.h>
#include <kenshi/AI/AITaskSystem.h>
#include <kenshi/AI/Blackboard.h>

#include <kenshi/gui/DatapanelGUI.h>
#include <kenshi/gui/OptionsWindow.h>

#include <mygui/MyGUI_Button.h>
#include <mygui/MyGUI_Delegate.h>
#include <mygui/MyGUI_Gui.h>
#include <mygui/MyGUI_LayerManager.h>
#include <mygui/MyGUI_RenderManager.h>
#include <mygui/MyGUI_ScrollBar.h>
#include <mygui/MyGUI_TabControl.h>
#include <mygui/MyGUI_TabItem.h>
#include <mygui/MyGUI_TextBox.h>
#include <mygui/MyGUI_Window.h>
#include <kenshi/gui/MapScreen.h>

#include <cstdio>
#include <cstring>
#include <string>

#include <excpt.h>


namespace {
typedef void (*Tick)(PlayerInterface*);
Tick tickOriginal = NULL;
static wchar_t logfile[MAX_PATH];

static DWORD lastCheck=0;

void report(const char* fmt,...) {
    char buf[1024];
    va_list args; va_start(args,fmt);
    _vsnprintf_s(buf,sizeof(buf),_TRUNCATE,fmt,args);
    va_end(args);
    FILE* out=NULL;
    if(_wfopen_s(&out,logfile,L"ab")==0 && out){
        fprintf(out,"%lu %s\r\n",GetTickCount(),buf); fclose(out);
    }
    OutputDebugStringA(buf); OutputDebugStringA("\n");
}
const lektor<Character*>& roster(PlayerInterface* p) {
    return static_cast<const PlayerInterface*>(p)->getAllPlayerCharacters();
}
// Kenshi dialog flags and result follow KEP kep-mod-tool/DevToolsPanel.cpp.

// Order: ja en zh-CN de fr ru pt-BR es ko
static int crCode(std::string code){
 for(size_t i=0;i<code.size();++i){
  if(code[i]>='A' && code[i]<='Z')code[i]+='a'-'A';
  if(code[i]=='_')code[i]='-';
 }
 code=code.substr(0,code.find_first_of(".@"));
 std::string base=code.substr(0,code.find('-'));
 if(code=="cn" || code=="zh" || code=="zh-cn" || code=="chinese" || code=="schinese" ||
    code=="chinese-simplified" || code=="simplified-chinese" || code=="zh-hans" || code.find("zh-hans-")==0)return 2;
 if(base=="ja" || code=="jp" || code=="japanese")return 0;
 if(base=="de" || code=="german")return 3;
 if(base=="fr" || code=="french")return 4;
 if(base=="ru" || code=="russian")return 5;
 if(base=="pt" || code=="brazilian" || code=="portuguese")return 6;
 if(base=="es" || code=="spanish")return 7;
 if(base=="ko" || code=="korean" || code=="koreana")return 8;
 return 1;
}
static int crLanguage(){
 LocaleManager* m=LocaleManager::getInstance();
 const LocaleInfo* loc=m?m->getCurrentLocale():NULL;
 if(!loc)return 1;
 int a=crCode(loc->id),b=crCode(loc->steamCode);
 int n=(a==2||b==2)?2:(a==0||b==0)?0:a!=1?a:b;
 static int last=-1;
 if(last!=n){last=n;report("LOCALE id=%s steam=%s index=%d",loc->id.c_str(),loc->steamCode.c_str(),n);}
 return n;
}
static const char* crText(int key){
 static const char* const table[9][33]={
{"   |   %d\345\220\215   |   \350\267\235\351\233\242 %.1f",
"[\345\217\213\345\245\275]  ",
"[\344\270\255\347\253\213]  ",
"\350\277\221\343\201\204\351\240\206   |   %u \345\210\206\351\232\212   |   %u / %u",
"\345\211\215\343\201\270",
"\346\254\241\343\201\270",
"\343\202\255\343\203\243\343\203\263\343\202\273\343\203\253",
"\351\240\220\343\201\221\345\205\210\343\202\222\351\201\270\346\212\236  /  ",
"\351\201\270\346\212\236\343\201\227\343\201\237\345\210\206\351\232\212\343\201\253\345\212\240\345\205\245\343\201\247\343\201\215\343\201\252\343\201\217\343\201\252\343\201\243\343\201\237\343\201\237\343\202\201\343\200\201\351\240\220\343\201\221\345\205\245\343\202\214\343\202\222\344\270\255\346\255\242\343\201\227\343\201\276\343\201\227\343\201\237\343\200\202",
"\350\277\221\343\201\217\343\201\253\346\235\241\344\273\266\343\202\222\346\272\200\343\201\237\343\201\231\345\210\206\351\232\212\343\201\214\343\201\204\343\201\252\343\201\204\343\201\237\343\202\201\343\200\201\351\240\220\343\201\221\345\205\245\343\202\214\343\202\222\344\270\255\346\255\242\343\201\227\343\201\276\343\201\227\343\201\237\343\200\202",
"\343\200\214",
"\343\200\215\357\274\210\345\213\225\347\211\251\357\274\211",
"\343\200\215\357\274\210\344\272\272\345\236\213\357\274\211",
"\343\202\222\346\254\241\343\201\256\345\210\206\351\232\212\343\201\253\351\240\220\343\201\221\343\201\276\343\201\231\343\201\213\357\274\237\n",
"\345\217\213\345\245\275\357\274\210\345\220\214\347\233\237\357\274\211  ",
"\344\270\255\347\253\213  ",
"  /  \351\232\212\351\225\267 ",
"\n\345\210\206\351\232\212\343\201\250\343\201\250\343\202\202\343\201\253\347\247\273\345\213\225\343\201\227\343\200\201\346\210\246\351\227\230\343\201\253\345\217\202\345\212\240\343\201\231\343\202\213\345\240\264\345\220\210\343\201\214\343\201\202\343\202\212\343\201\276\343\201\231\343\200\202",
"\343\202\222\345\260\202\347\224\250\345\213\242\345\212\233\343\201\247\343\201\235\343\201\256\345\240\264\343\201\253\345\276\205\346\251\237\343\201\225\343\201\233\343\201\276\343\201\231\343\201\213\357\274\237",
"\n\347\217\276\345\234\250\343\201\256\344\273\225\344\272\213\343\201\250\350\241\214\345\213\225\346\214\207\347\244\272\343\201\257\350\247\243\351\231\244\343\201\225\343\202\214\343\201\276\343\201\231\343\200\202",
"\345\267\246\343\201\213\343\202\211",
"\344\270\212\343\201\213\343\202\211",
"\345\271\205",
"\351\253\230\343\201\225",
"\351\240\220\343\201\221\345\205\210\357\274\232\343\201\235\343\201\256\345\240\264\345\276\205\346\251\237",
"\351\240\220\343\201\221\345\205\210\357\274\232\345\217\213\345\245\275\357\274\210\345\220\214\347\233\237\357\274\211\343\201\256\343\201\277",
"\351\240\220\343\201\221\345\205\210\357\274\232\344\270\255\347\253\213\343\201\256\343\201\277",
"\351\240\220\343\201\221\345\205\210\357\274\232\345\217\213\345\245\275\343\203\273\344\270\255\347\253\213",
"\351\240\220\343\201\221\343\202\213\343\203\234\343\202\277\343\203\263\343\202\222\350\241\250\347\244\272",
"\345\210\235\346\234\237\345\200\244\343\201\253\346\210\273\343\201\231",
"\344\277\235\345\255\230\343\201\227\343\201\246\351\226\211\343\201\230\343\202\213",
"\351\240\220\343\201\221\343\202\213\343\203\234\343\202\277\343\203\263\350\250\255\345\256\232",
"\351\240\220\343\201\221\343\202\213"},
{"   |   %d members / %.1f",
"[Ally]  ",
"[Neutral]  ",
"Nearest first / %u squads / %u of %u",
"Back",
"Next",
"Cancel",
"Choose a squad  ",
"The selected squad is no longer available. Transfer cancelled.",
"No eligible squad nearby. Transfer cancelled.",
"\342\200\234",
"\342\200\235 (animal)",
"\342\200\235 (humanoid)",
"\nTransfer to this squad?\n",
"Ally  ",
"Neutral  ",
"  /  Leader  ",
"\nThey may travel and fight with the squad.",
"\nLeave here with Companion Reserve?",
"\nCurrent jobs and orders will be cleared.",
"Left",
"Top",
"Width",
"Height",
"Stay here",
"Allied squads only",
"Neutral squads only",
"Allied and neutral squads",
"Show the Reserve button",
"Reset",
"Save and close",
"Reserve settings",
"Reserve"},
{"   |   %d \345\220\215 / \350\267\235\347\246\273 %.1f",
"[\347\233\237\345\217\213]  ",
"[\344\270\255\347\253\213]  ",
"\346\214\211\350\267\235\347\246\273\346\216\222\345\272\217 / %u \346\224\257\345\260\217\351\230\237 / %u / %u",
"\344\270\212\344\270\200\351\241\265",
"\344\270\213\344\270\200\351\241\265",
"\345\217\226\346\266\210",
"\351\200\211\346\213\251\345\260\217\351\230\237  ",
"\346\211\200\351\200\211\345\260\217\351\230\237\345\267\262\346\227\240\346\263\225\345\212\240\345\205\245\357\274\214\345\267\262\345\217\226\346\266\210\345\257\204\347\225\231\343\200\202",
"\351\231\204\350\277\221\346\262\241\346\234\211\347\254\246\345\220\210\346\235\241\344\273\266\347\232\204\345\260\217\351\230\237\357\274\214\345\267\262\345\217\226\346\266\210\345\257\204\347\225\231\343\200\202",
"\342\200\234",
"\342\200\235\357\274\210\345\212\250\347\211\251\357\274\211",
"\342\200\235\357\274\210\344\272\272\345\275\242\357\274\211",
"\n\350\246\201\345\212\240\345\205\245\344\273\245\344\270\213\345\260\217\351\230\237\345\220\227\357\274\237\n",
"\347\233\237\345\217\213  ",
"\344\270\255\347\253\213  ",
"  /  \351\230\237\351\225\277  ",
"\n\345\217\257\350\203\275\351\232\217\345\260\217\351\230\237\347\247\273\345\212\250\345\271\266\345\217\202\345\212\240\346\210\230\346\226\227\343\200\202",
"\n\350\246\201\347\225\231\345\234\250\345\216\237\345\234\260\345\276\205\345\221\275\345\220\227\357\274\237",
"\n\345\275\223\345\211\215\345\267\245\344\275\234\345\222\214\346\214\207\344\273\244\345\260\206\350\242\253\346\270\205\351\231\244\343\200\202",
"\350\267\235\345\267\246\344\276\247",
"\350\267\235\351\241\266\351\203\250",
"\345\256\275\345\272\246",
"\351\253\230\345\272\246",
"\347\225\231\345\234\250\345\216\237\345\234\260",
"\344\273\205\347\233\237\345\217\213",
"\344\273\205\344\270\255\347\253\213",
"\347\233\237\345\217\213\345\222\214\344\270\255\347\253\213",
"\346\230\276\347\244\272\345\257\204\347\225\231\346\214\211\351\222\256",
"\346\201\242\345\244\215\351\273\230\350\256\244",
"\344\277\235\345\255\230\345\271\266\345\205\263\351\227\255",
"\345\257\204\347\225\231\346\214\211\351\222\256\350\256\276\347\275\256",
"\345\257\204\347\225\231"},
{"   |   %d Mitglieder / %.1f",
"[Verb\303\274ndet]  ",
"[Neutral]  ",
"Nach Entfernung / %u Trupps / %u von %u",
"Zur\303\274ck",
"Weiter",
"Abbrechen",
"Trupp w\303\244hlen  ",
"Der gew\303\244hlte Trupp ist nicht mehr verf\303\274gbar. Wechsel abgebrochen.",
"Kein passender Trupp in der N\303\244he. Wechsel abgebrochen.",
"\342\200\236",
"\342\200\234 (Tier)",
"\342\200\234 (humanoid)",
"\nDiesem Trupp anschlie\303\237en?\n",
"Verb\303\274ndet  ",
"Neutral  ",
"  /  Anf\303\274hrer  ",
"\nKann mit dem Trupp reisen und k\303\244mpfen.",
"\nHier in Reserve bleiben?",
"\nAktuelle Aufgaben und Befehle werden gel\303\266scht.",
"Von links",
"Von oben",
"Breite",
"H\303\266he",
"Hier warten",
"Nur verb\303\274ndete Trupps",
"Nur neutrale Trupps",
"Verb\303\274ndete und neutrale Trupps",
"Reserve-Schaltfl\303\244che anzeigen",
"Zur\303\274cksetzen",
"Speichern und schlie\303\237en",
"Reserve",
"Reserve"},
{"   |   %d membres / %.1f",
"[Alli\303\251]  ",
"[Neutre]  ",
"Par distance / %u groupes / %u sur %u",
"Pr\303\251c\303\251dent",
"Suivant",
"Annuler",
"Choisir un groupe  ",
"Le groupe choisi est indisponible. Transfert annul\303\251.",
"Aucun groupe compatible \303\240 proximit\303\251. Transfert annul\303\251.",
"\302\253 ",
" \302\273 (animal)",
" \302\273 (humano\303\257de)",
"\nRejoindre ce groupe ?\n",
"Alli\303\251  ",
"Neutre  ",
"  /  Chef  ",
"\nPeut voyager et combattre avec le groupe.",
"\nRester ici en r\303\251serve ?",
"\nLes t\303\242ches et ordres en cours seront effac\303\251s.",
"Depuis la gauche",
"Depuis le haut",
"Largeur",
"Hauteur",
"Attendre ici",
"Groupes alli\303\251s uniquement",
"Groupes neutres uniquement",
"Groupes alli\303\251s et neutres",
"Afficher le bouton R\303\251serve",
"R\303\251initialiser",
"Enregistrer et fermer",
"R\303\251serve",
"R\303\251serve"},
{"   |   \320\241\320\276\321\201\321\202\320\260\320\262 %d / %.1f",
"[\320\241\320\276\321\216\320\267\320\275\320\270\320\272\320\270]  ",
"[\320\235\320\265\320\271\321\202\321\200\320\260\320\273\321\213]  ",
"\320\237\320\276 \321\200\320\260\321\201\321\201\321\202\320\276\321\217\320\275\320\270\321\216 / \320\236\321\202\321\200\321\217\320\264\320\276\320\262 %u / %u \320\270\320\267 %u",
"\320\235\320\260\320\267\320\260\320\264",
"\320\224\320\260\320\273\320\265\320\265",
"\320\236\321\202\320\274\320\265\320\275\320\260",
"\320\222\321\213\320\261\321\200\320\260\321\202\321\214 \320\276\321\202\321\200\321\217\320\264  ",
"\320\222\321\213\320\261\321\200\320\260\320\275\320\275\321\213\320\271 \320\276\321\202\321\200\321\217\320\264 \320\275\320\265\320\264\320\276\321\201\321\202\321\203\320\277\320\265\320\275. \320\237\320\265\321\200\320\265\321\205\320\276\320\264 \320\276\321\202\320\274\320\265\320\275\321\221\320\275.",
"\320\240\321\217\320\264\320\276\320\274 \320\275\320\265\321\202 \320\277\320\276\320\264\321\205\320\276\320\264\321\217\321\211\320\270\321\205 \320\276\321\202\321\200\321\217\320\264\320\276\320\262. \320\237\320\265\321\200\320\265\321\205\320\276\320\264 \320\276\321\202\320\274\320\265\320\275\321\221\320\275.",
"\302\253",
"\302\273 (\320\266\320\270\320\262\320\276\321\202\320\275\320\276\320\265)",
"\302\273 (\320\263\321\203\320\274\320\260\320\275\320\276\320\270\320\264)",
"\n\320\237\320\265\321\200\320\265\320\262\320\265\321\201\321\202\320\270 \320\262 \321\215\321\202\320\276\321\202 \320\276\321\202\321\200\321\217\320\264?\n",
"\320\241\320\276\321\216\320\267\320\275\320\270\320\272\320\270  ",
"\320\235\320\265\320\271\321\202\321\200\320\260\320\273\321\213  ",
"  /  \320\233\320\270\320\264\320\265\321\200  ",
"\n\320\234\320\276\320\266\320\265\321\202 \320\277\321\203\321\202\320\265\321\210\320\265\321\201\321\202\320\262\320\276\320\262\320\260\321\202\321\214 \320\270 \321\201\321\200\320\260\320\266\320\260\321\202\321\214\321\201\321\217 \320\262\320\274\320\265\321\201\321\202\320\265 \321\201 \320\276\321\202\321\200\321\217\320\264\320\276\320\274.",
"\n\320\236\321\201\321\202\320\260\320\262\320\270\321\202\321\214 \320\267\320\264\320\265\321\201\321\214 \320\262 \321\200\320\265\320\267\320\265\321\200\320\262\320\265?",
"\n\320\242\320\265\320\272\321\203\321\211\320\270\320\265 \320\267\320\260\320\264\320\260\320\275\320\270\321\217 \320\270 \320\277\321\200\320\270\320\272\320\260\320\267\321\213 \320\261\321\203\320\264\321\203\321\202 \321\201\320\261\321\200\320\276\321\210\320\265\320\275\321\213.",
"\320\236\321\202\321\201\321\202\321\203\320\277 \321\201\320\273\320\265\320\262\320\260",
"\320\236\321\202\321\201\321\202\321\203\320\277 \321\201\320\262\320\265\321\200\321\205\321\203",
"\320\250\320\270\321\200\320\270\320\275\320\260",
"\320\222\321\213\321\201\320\276\321\202\320\260",
"\320\226\320\264\320\260\321\202\321\214 \320\267\320\264\320\265\321\201\321\214",
"\320\242\320\276\320\273\321\214\320\272\320\276 \321\201\320\276\321\216\320\267\320\275\320\270\320\272\320\270",
"\320\242\320\276\320\273\321\214\320\272\320\276 \320\275\320\265\320\271\321\202\321\200\320\260\320\273\321\213",
"\320\241\320\276\321\216\320\267\320\275\320\270\320\272\320\270 \320\270 \320\275\320\265\320\271\321\202\321\200\320\260\320\273\321\213",
"\320\237\320\276\320\272\320\260\320\267\321\213\320\262\320\260\321\202\321\214 \320\272\320\275\320\276\320\277\320\272\321\203 \302\253\320\240\320\265\320\267\320\265\321\200\320\262\302\273",
"\320\241\320\261\321\200\320\276\321\201\320\270\321\202\321\214",
"\320\241\320\276\321\205\321\200\320\260\320\275\320\270\321\202\321\214 \320\270 \320\267\320\260\320\272\321\200\321\213\321\202\321\214",
"\320\240\320\265\320\267\320\265\321\200\320\262",
"\320\240\320\265\320\267\320\265\321\200\320\262"},
{"   |   %d membros / %.1f",
"[Aliado]  ",
"[Neutro]  ",
"Por dist\303\242ncia / %u esquadr\303\265es / %u de %u",
"Anterior",
"Pr\303\263ximo",
"Cancelar",
"Escolher esquadr\303\243o  ",
"O esquadr\303\243o escolhido n\303\243o est\303\241 dispon\303\255vel. Transfer\303\252ncia cancelada.",
"Nenhum esquadr\303\243o compat\303\255vel por perto. Transfer\303\252ncia cancelada.",
"\342\200\234",
"\342\200\235 (animal)",
"\342\200\235 (humanoide)",
"\nTransferir para este esquadr\303\243o?\n",
"Aliado  ",
"Neutro  ",
"  /  L\303\255der  ",
"\nPode viajar e lutar com o esquadr\303\243o.",
"\nDeixar aqui na reserva?",
"\nAs tarefas e ordens atuais ser\303\243o apagadas.",
"Da esquerda",
"Do topo",
"Largura",
"Altura",
"Esperar aqui",
"S\303\263 aliados",
"S\303\263 neutros",
"Aliados e neutros",
"Mostrar bot\303\243o Reserva",
"Restaurar",
"Salvar e fechar",
"Reserva",
"Reserva"},
{"   |   %d miembros / %.1f",
"[Aliado]  ",
"[Neutral]  ",
"Por distancia / %u escuadrones / %u de %u",
"Anterior",
"Siguiente",
"Cancelar",
"Elegir escuadr\303\263n  ",
"El escuadr\303\263n elegido ya no est\303\241 disponible. Traslado cancelado.",
"No hay escuadrones aptos cerca. Traslado cancelado.",
"\302\253",
"\302\273 (animal)",
"\302\273 (humanoide)",
"\n\302\277Trasladar a este escuadr\303\263n?\n",
"Aliado  ",
"Neutral  ",
"  /  L\303\255der  ",
"\nPuede viajar y luchar con el escuadr\303\263n.",
"\n\302\277Dejar aqu\303\255 en la reserva?",
"\nSe borrar\303\241n las tareas y \303\263rdenes actuales.",
"Desde la izquierda",
"Desde arriba",
"Ancho",
"Alto",
"Esperar aqu\303\255",
"Solo aliados",
"Solo neutrales",
"Aliados y neutrales",
"Mostrar el bot\303\263n Reserva",
"Restablecer",
"Guardar y cerrar",
"Reserva",
"Reserva"},
{"   |   %d\353\252\205 / \352\261\260\353\246\254 %.1f",
"[\353\217\231\353\247\271]  ",
"[\354\244\221\353\246\275]  ",
"\352\260\200\352\271\214\354\232\264 \354\210\234 / \353\266\204\353\214\200 %u\352\260\234 / %u / %u",
"\354\235\264\354\240\204",
"\353\213\244\354\235\214",
"\354\267\250\354\206\214",
"\353\266\204\353\214\200 \354\204\240\355\203\235  ",
"\354\204\240\355\203\235\355\225\234 \353\266\204\353\214\200\354\227\220 \355\225\251\353\245\230\355\225\240 \354\210\230 \354\227\206\354\226\264 \354\267\250\354\206\214\355\226\210\354\212\265\353\213\210\353\213\244.",
"\352\267\274\354\262\230\354\227\220 \354\241\260\352\261\264\354\227\220 \353\247\236\353\212\224 \353\266\204\353\214\200\352\260\200 \354\227\206\354\226\264 \354\267\250\354\206\214\355\226\210\354\212\265\353\213\210\353\213\244.",
"\343\200\214",
"\343\200\215 (\353\217\231\353\254\274)",
"\343\200\215 (\354\235\270\352\260\204\355\230\225)",
"\n\353\213\244\354\235\214 \353\266\204\353\214\200\354\227\220 \355\225\251\353\245\230\354\213\234\355\202\244\352\262\240\354\212\265\353\213\210\352\271\214?\n",
"\353\217\231\353\247\271  ",
"\354\244\221\353\246\275  ",
"  /  \353\266\204\353\214\200\354\236\245  ",
"\n\353\266\204\353\214\200\354\231\200 \355\225\250\352\273\230 \354\235\264\353\217\231\355\225\230\352\263\240 \354\240\204\355\210\254\354\227\220 \354\260\270\354\227\254\355\225\240 \354\210\230 \354\236\210\354\212\265\353\213\210\353\213\244.",
"\n\354\235\264\352\263\263\354\227\220\354\204\234 \353\214\200\352\270\260\354\213\234\355\202\244\352\262\240\354\212\265\353\213\210\352\271\214?",
"\n\355\230\204\354\236\254 \354\236\221\354\227\205\352\263\274 \353\252\205\353\240\271\354\235\264 \354\264\210\352\270\260\355\231\224\353\220\251\353\213\210\353\213\244.",
"\354\231\274\354\252\275\354\227\220\354\204\234",
"\354\234\204\354\227\220\354\204\234",
"\353\204\210\353\271\204",
"\353\206\222\354\235\264",
"\354\240\234\354\236\220\353\246\254 \353\214\200\352\270\260",
"\353\217\231\353\247\271\353\247\214",
"\354\244\221\353\246\275\353\247\214",
"\353\217\231\353\247\271 \353\260\217 \354\244\221\353\246\275",
"\353\247\241\352\270\260\352\270\260 \353\262\204\355\212\274 \355\221\234\354\213\234",
"\354\264\210\352\270\260\355\231\224",
"\354\240\200\354\236\245 \355\233\204 \353\213\253\352\270\260",
"\353\247\241\352\270\260\352\270\260 \354\204\244\354\240\225",
"\353\247\241\352\270\260\352\270\260"}
 };
 return table[crLanguage()][key];
}
static const char* crPackage(){
 static const char* const ids[]={"8120003-Lolu_CompanionReserve.mod","8120103-Lolu_CompanionReserve.mod","8120203-Lolu_CompanionReserve.mod","8120303-Lolu_CompanionReserve.mod","8120403-Lolu_CompanionReserve.mod","8120503-Lolu_CompanionReserve.mod","8120603-Lolu_CompanionReserve.mod","8120703-Lolu_CompanionReserve.mod","8120803-Lolu_CompanionReserve.mod"};
 return ids[crLanguage()];
}

// Save the flag only on per-character records, never on the race or squad template.
// Live Dialogue addresses are session-local keys, removed at destruction.
namespace memoryCR {
static CRITICAL_SECTION gate;
struct Lock {
 Lock(){EnterCriticalSection(&gate);}
 ~Lock(){LeaveCriticalSection(&gate);}
};
struct Entry {
 std::string name,faction,leader,squad;
 float x,z;
 bool animal,live;
 DWORD seen;
 Entry():x(0),z(0),animal(false),live(false),seen(0){}
};
typedef std::map<int,Entry> Index;
Index entries;
bool valid(float x,float z){return fabs(x)<1000000 && fabs(z)<1000000;}
std::string pack(const Index& src){
 std::ostringstream out;out.imbue(std::locale::classic());out.precision(9);
 out<<src.size();
 for(auto i=src.begin();i!=src.end();++i){
  const Entry& e=i->second;
  out<<" "<<i->first<<" "<<e.x<<" "<<e.z<<" "<<e.animal;
  const std::string* fields[]={&e.name,&e.faction,&e.leader,&e.squad};
  for(int k=0;k<4;++k)out<<" "<<fields[k]->size()<<":"<<*fields[k];
 }
 return out.str();
}
bool unpack(const std::string& s,Index& dst){
 if(s.size()>4194304)return false;
 std::istringstream in(s);in.imbue(std::locale::classic());
 unsigned n;Index tmp;
 if(!(in>>n)||n>4096)return false;
 for(unsigned j=0;j<n;++j){
  int id;Entry e;
  if(!(in>>id>>e.x>>e.z>>e.animal)||id<=0||tmp.count(id)||!valid(e.x,e.z))return false;
  std::string* fields[]={&e.name,&e.faction,&e.leader,&e.squad};
  for(int k=0;k<4;++k){
   unsigned len;
   if(!(in>>len)||len>8192||in.get()!=':')return false;
   fields[k]->resize(len);
   if(len && !in.read(&(*fields[k])[0],len))return false;
  }
  tmp[id]=e;
 }
 if(in.peek()!=EOF)return false;
 dst.swap(tmp);return true;
}
struct Tag { bool restore; Platoon* squad; int id; Tag():restore(false),squad(NULL),id(0){} };
static std::map<Dialogue*,Tag> tags;
const char* key="Lolu_CR_directory_v1";
const char* idKey="Lolu_CR_id_v1";
typedef void (*PlayerIO)(PlayerInterface*,GameData*);
PlayerIO saveP=NULL,loadP=NULL;
bool indexReady=false;
void saveIndex(PlayerInterface* p,GameData* data){
 saveP(p,data);
 if(!indexReady||!data)return;
 Index copy;{Lock l;copy=entries;}
 if(copy.empty())data->sdata.erase(key);
 else data->sdata[key]=pack(copy);
 report("CR_INDEX_SAVE count=%u",(unsigned)copy.size());
}
void loadIndex(PlayerInterface* p,GameData* data){
 Index tmp;bool ok=true;
 if(data){
  auto i=data->sdata.find(key);
  if(i!=data->sdata.end())ok=unpack(i->second,tmp);
 }
 report("CR_INDEX_LOAD count=%u valid=%d",(unsigned)tmp.size(),ok);
 {Lock l;entries.swap(tmp);}
 loadP(p,data);
}
int allocate(){
 static unsigned seq=GetTickCount()&0x3fffffff;
 do{seq=seq%0x7ffffffe + 1;}while(entries.count(seq));
 return (int)seq;
}
void capture(Character* c){
 Entry e;
 Ogre::Vector3 pos=c->getPosition();
 if(!valid(pos.x,pos.z))return;
 e.x=pos.x;e.z=pos.z;e.name=c->getName();e.animal=c->isAnimal()!=NULL;
 e.faction=c->getFaction()->name;e.squad=c->platoon->me->getPlatoonStringID();
 Character* lead=c->platoon->getSquadLeader();
 if(lead && lead!=c)e.leader=lead->getName();
 e.live=true;e.seen=GetTickCount();
 Lock l;auto i=tags.find(c->dialogue);
 if(i!=tags.end())entries[i->second.id]=e;
}
static const char* marker="Lolu_CR_reserved_v1";
static const int magic=0x435201;
static bool ready=false;
void tag(Dialogue* d,bool restore,Platoon* squad=NULL,int id=0){
 if(!d)return;
 Lock l;Tag& t=tags[d];t.restore=restore;t.squad=squad;if(id>0)t.id=id;else if(!t.id)t.id=allocate();
}
bool forget(Dialogue* d,bool remove=true){
 Lock l;auto i=tags.find(d);if(i==tags.end())return false;
 int id=i->second.id;
 if(remove)entries.erase(id);
 else if(entries.count(id))entries[id].live=false;
 tags.erase(i);return true;
}
bool known(Dialogue* d){Lock l;return tags.count(d)!=0;}
size_t count(){Lock l;return tags.size();}
bool individual(GameData* data){
 return data && (data->type==GAMESTATE_CHARACTER || data->type==GAMESTATE_AI ||
                  data->type==AI_STATE || data->type==SAVED_STATE || data->type==STATE);
}
void writeFlag(Dialogue* d,GameData* data,const char* via){
 if(!d || !data || !ready)return;
 bool marked=known(d);
 if(!individual(data)){
    if(marked)report("CR_SKIP_SAVE via=%s type=%d",via,(int)data->type);
    return;
 }
 if(!marked){
    data->idata.erase(idKey);
    if(data->idata.find(marker)!=data->idata.end())data->idata.erase(marker);
    return;
 }
 Character* c=d->me;
 if(!c || c->dialogue!=d || !c->getFaction())return;
 if(c->getFaction()->isPlayer || c->isDead()){
    data->idata.erase(idKey);data->idata.erase(marker);forget(d);return;
 }
 {Lock l;auto i=tags.find(d);if(i==tags.end())return;data->idata[idKey]=i->second.id;}
 data->idata[marker]=magic;
 report("CR_SAVE via=%s type=%d dialogue=%p",via,(int)data->type,d);
}
void readFlag(Dialogue* d,GameData* data,const char* via){
 if(!ready || !d || !individual(data))return;
 auto it=data->idata.find(marker);
 if(it==data->idata.end() || it->second!=magic)return;
 auto id=data->idata.find(idKey);
 tag(d,true,NULL,id==data->idata.end()?0:id->second);
 report("CR_LOAD via=%s type=%d dialogue=%p",via,(int)data->type,d);
}
typedef void (*DialogIO)(Dialogue*,GameData*);
typedef void (*AIIO)(AI*,GameData*);
DialogIO saveD=NULL,loadD=NULL;
AIIO saveA=NULL,loadA=NULL;
void (*destroyD)(Dialogue*)=NULL;
void (*recheck)(Platoon*)=NULL;
void onSaveD(Dialogue* d,GameData* data){saveD(d,data);writeFlag(d,data,"dialogue");}
void onLoadD(Dialogue* d,GameData* data){loadD(d,data);readFlag(d,data,"dialogue");}
void onSaveA(AI* a,GameData* data){saveA(a,data);if(a->me)writeFlag(a->me->dialogue,data,"ai");}
void onLoadA(AI* a,GameData* data){loadA(a,data);if(a->me)readFlag(a->me->dialogue,data,"ai");}
void onDestroy(Dialogue* d){
 if(forget(d,false))report("CR_RELEASE dialogue=%p",d);
 destroyD(d);
}
void keep(Platoon* pl){
 if(pl && !pl->isPersistentSquad())pl->setPersistentSquad(true);
}
void onRecheck(Platoon* pl){
 bool retain=false;
 if(ready && pl){
    Lock lock;
    for(auto it=tags.begin();it!=tags.end();++it){
       if(it->second.squad==pl){retain=true;break;}
    }
 }
 recheck(pl);
 if(retain){keep(pl);report("CR_KEEP squad=%p persistent=%d",pl,(int)pl->isPersistentSquad());}
}
void service(PlayerInterface* p){
 if(!ready || !count() || ou->isLoadingFromASaveGame())return;
 const lektor<Character*>& list=roster(p);
 for(unsigned i=0;i<list.size();++i){
    Character* c=list[i];
    if(c && c->getFaction()==p->getFaction() && forget(c->dialogue))
       report("RETURN_ROSTER ptr=%p name=%s animal=%d",c,c->getName().c_str(),c->isAnimal()!=NULL);
 }
 if(!count())return;
 // Resolve via live game objects only, never via a pointer from an old save.
 const auto& live=ou->getCharacterUpdateList();
 for(auto it=live.begin();it!=live.end();++it){
    Character* c=*it;
    if(!c || !c->dialogue)continue;
    Dialogue* d=c->dialogue;
    bool needs=false;
    { Lock l;auto pos=tags.find(d);if(pos==tags.end())continue;needs=pos->second.restore; }
    if(!c->getFaction() || !c->platoon || !c->platoon->me || d->me!=c)continue;
    if(c->getFaction()->isPlayer || c->isDead()){forget(d);continue;}
    keep(c->platoon->me);
    tag(d,needs,c->platoon->me);
    capture(c);
    if(!needs)continue;
    GameData* pkg=ou->gamedata.getData(crPackage(),DIALOGUE_PACKAGE);
    if(!pkg)continue;
    d->clearConversationList(EV_PLAYER_TALK_TO_ME);
    d->addDialoguePackage(pkg);
    tag(d,false,c->platoon->me);
    report("CR_RESTORE ptr=%p name=%s animal=%d talk=%d persistent=%d",c,c->getName().c_str(),c->isAnimal()!=NULL,d->hasDialogueEvent(EV_PLAYER_TALK_TO_ME),c->platoon->me->isPersistentSquad());
 }
}
template<class T> bool hook(intptr_t addr,T fn,T* orig,const char* name){
 bool ok=addr && KenshiLib::SUCCESS==KenshiLib::AddHook(addr,(void*)fn,orig);
 report("CR_HOOK %s=%d",name,ok);return ok;
}
void install(){
 InitializeCriticalSection(&gate);
 bool life=hook(KenshiLib::GetRealAddress(&Dialogue::_DESTRUCTOR),&onDestroy,&destroyD,"destroy");
 if(!life)return;
 bool d=hook(KenshiLib::GetRealAddress(&Dialogue::load),&onLoadD,&loadD,"dialogueLoad") &&
        hook(KenshiLib::GetRealAddress(&Dialogue::save),&onSaveD,&saveD,"dialogueSave");
 bool a=hook(KenshiLib::GetRealAddress(&AI::load),&onLoadA,&loadA,"aiLoad") &&
        hook(KenshiLib::GetRealAddress(&AI::save),&onSaveA,&saveA,"aiSave");
 bool u=hook(KenshiLib::GetRealAddress(&Platoon::_NV_reCheckPersistenceOnUnload),&onRecheck,&recheck,"unload");
 ready=d||a;
 indexReady=ready && hook(KenshiLib::GetRealAddress(&PlayerInterface::loadFromSerialise),&loadIndex,&loadP,"indexLoad") &&
        hook(KenshiLib::GetRealAddress(&PlayerInterface::serialise),&saveIndex,&saveP,"indexSave");
 report("CR_READY save=%d unload=%d",ready,u);
}
}

struct Confirm {
    UINT_PTR id, player, host, fid, lead;
    unsigned leadSerial; bool allied; int choice;
    unsigned serial;
    bool waiting, accepted;
    void reply(int button){
        if(!waiting)return;
        waiting=false;
        accepted=(button==2);
        report(accepted?"CONFIRMED result=%d":"CANCEL result=%d",button);
    }
};
static Confirm prompt={0};
static int mode=3;
struct Host {
    Faction* faction;
    ActivePlatoon* squad;
    Character* leader;
    bool ally;
    float d2;
};
static bool allowed(int m,bool allied,bool hostile){
    return !hostile && (m & (allied?1:2))!=0;
}
namespace picker {
struct Row {
 UINT_PTR host,fid,lead;
 unsigned serial;
 bool ally;
 float d2;
 std::string text;
};
std::vector<Row> rows;
bool nearer(const Row& a,const Row& b){return a.d2<b.d2;}
void collect(const Host& h){
 Row r;
 r.host=(UINT_PTR)h.squad;r.fid=(UINT_PTR)h.faction;r.lead=(UINT_PTR)h.leader;
 r.serial=h.leader->getHandle().serial;r.ally=h.ally;r.d2=h.d2;
 char info[96];sprintf_s(info,sizeof(info),crText(0),h.squad->getSquadSize(),sqrt((double)h.d2));
 r.text=std::string(r.ally?crText(1):crText(2))+h.faction->name+"   /   "+h.leader->getName()+info;
 std::replace(r.text.begin(),r.text.end(),'#',' ');
 rows.push_back(r);
}
const int pageSize=6;
size_t start=0;
bool chosen=false;
MyGUI::Button* items[pageSize];
MyGUI::Button *prevButton,*nextButton;
MyGUI::TextBox* heading;
MyGUI::Window* window(){
 MyGUI::Widget* w=MyGUI::Gui::getInstance().findWidgetT("CRPickHost",false);
 return w?w->castType<MyGUI::Window>(false):NULL;
}
void render(){
 char label[128];
 sprintf_s(label,sizeof(label),crText(3),(unsigned)rows.size(),(unsigned)(start/pageSize+1),(unsigned)((rows.size()+pageSize-1)/pageSize));
 heading->setCaption(label);
 for(int i=0;i<pageSize;++i){
  size_t n=start+i;
  if(n<rows.size())items[i]->setCaption(rows[n].text);
  items[i]->setVisible(n<rows.size());
 }
 prevButton->setVisible(start>0);
 nextButton->setVisible(start+pageSize<rows.size());
}
void cancel(MyGUI::Widget*){
 chosen=false;rows.clear();
 MyGUI::Window* w=window();if(w)w->setVisible(false);
}
void closeList(MyGUI::Window*,const std::string& name){if(name=="close")cancel(NULL);}
void click(MyGUI::Widget* sender){
 if(sender==prevButton || sender==nextButton){
  if(sender==prevButton && start>=pageSize)start-=pageSize;
  if(sender==nextButton && start+pageSize<rows.size())start+=pageSize;
  render();return;
 }
 for(int i=0;i<pageSize;++i)if(sender==items[i] && start+i<rows.size()){
  const Row& r=rows[start+i];
  prompt.host=r.host;prompt.fid=r.fid;prompt.lead=r.lead;prompt.leadSerial=r.serial;prompt.allied=r.ally;
  report("PICK row=%u host=%p",(unsigned)(start+i+1),(void*)r.host);
  cancel(NULL);chosen=true;return;
 }
}
MyGUI::Button* button(MyGUI::Widget* parent,const std::string& id,float x,float y,float width,const char* title){
 MyGUI::Button* b=parent->createWidgetReal<MyGUI::Button>("Kenshi_Button1",x,y,width,0.103f,MyGUI::Align::Default,id);
 b->setCaption(title);b->setFontHeight(15);
 b->eventMouseButtonClick+=MyGUI::newDelegate(click);
 return b;
}
void openList(const std::string& name){
 std::stable_sort(rows.begin(),rows.end(),nearer);
 start=0;chosen=false;
 MyGUI::Window* w=window();
 if(!w){
  w=MyGUI::Gui::getInstance().createWidgetReal<MyGUI::Window>("Kenshi_WindowCX",0.21f,0.19f,0.58f,0.62f,MyGUI::Align::Center,"Window","CRPickHost");
  w->eventWindowButtonPressed+=MyGUI::newDelegate(closeList);
  MyGUI::Widget* client=w->getClientWidget();
  heading=client->createWidgetReal<MyGUI::TextBox>("Kenshi_GenericTextBoxFlat",0.04f,0.015f,0.92f,0.075f,MyGUI::Align::Default,"CRPickHeading");
  heading->setFontHeight(15);
  for(int i=0;i<pageSize;++i)items[i]=button(client,std::string("CRHostRow")+char('0'+i),0.035f,0.10f+i*0.12f,0.93f,"");
  prevButton=button(client,"CRPrev",0.035f,0.86f,0.25f,crText(4));
  nextButton=button(client,"CRNext",0.715f,0.86f,0.25f,crText(5));
  MyGUI::Button* exitButton=client->createWidgetReal<MyGUI::Button>("Kenshi_Button1",0.33f,0.86f,0.34f,0.103f,MyGUI::Align::Default,"CRPickCancel");
  exitButton->setCaption(crText(6));
  exitButton->eventMouseButtonClick+=MyGUI::newDelegate(cancel);
 }
 w->setCaption(std::string(crText(7))+name);
 render();w->setVisible(true);MyGUI::LayerManager::getInstance().upLayerItem(w);
 report("HOST_LIST count=%u",(unsigned)rows.size());
}
}

Host findHost(Character* c,Faction* pf,Faction* reserve,bool confirm){
    Host best={0};
    best.d2=100.0f*100.0f;
    if(!mode || !pf->relations || (confirm && !prompt.host))return best;
    const lektor<Faction*>* all=ou->factionMgr->getAllFactions();
    if(!all)return best;
    Faction* empty=ou->factionMgr->getEmptyFaction();
    const Ogre::Vector3 pos=c->getPosition();
    for(unsigned i=0;i<all->size();++i){
        Faction* q=(*all)[i];
        if(!q || q==pf || q==reserve || q==empty || q->isPlayer || !q->relations)continue;
        if(confirm && (UINT_PTR)q!=prompt.fid)continue;
        const lektor<Platoon*>* squads=q->getActivePlatoons();
        if(!squads || !squads->size())continue;
        bool ally=pf->relations->isAlly(q);
        if(!allowed(mode,ally,pf->relations->isEnemy(q)||q->relations->isEnemy(pf)))continue;
        if(confirm && ally!=prompt.allied)continue;
        for(unsigned j=0;j<squads->size();++j){
            Platoon* pl=(*squads)[j];
            if(!pl || pl->isDead || !pl->squadTemplate)continue;
            ActivePlatoon* ap=pl->activePlatoon;
            if(!ap || ap->me!=pl || ap->isAnimalsOnly || (confirm && (UINT_PTR)ap!=prompt.host))continue;
            Character* lead=ap->getSquadLeader();
            if(!lead || lead==c || lead->platoon!=ap || lead->getFaction()!=q || lead->isAnimal())continue;
            if(confirm && ((UINT_PTR)lead!=prompt.lead || lead->getHandle().serial!=prompt.leadSerial))continue;
            float d=(lead->getPosition()-pos).squaredLength();
            if(!(d<=10000.0f) || lead->isDead() || lead->isUnconcious() || lead->isBeingCarried() ||
               lead->isSlave()==IS_SLAVE || lead->isInCombatMode(true,true) ||
               lead->isEnemy(c,false) || c->isEnemy(lead,false))continue;
            Host entry={q,ap,lead,ally,d};
            if(!confirm)picker::collect(entry);
            if(!best.squad || d<best.d2)best=entry;
        }
    }
    return best;
}

void deposit(PlayerInterface* p, UINT_PTR approved=0, unsigned serial=0, bool picked=false) {
    if(!memoryCR::ready){report("STOP persistence hooks unavailable");return;}
    if(!ou->factionMgr || !p->getFaction() || p->getCharacterEditMode()) {report("STOP world/editor");return;}
    Faction* f=ou->factionMgr->getFactionByStringID("8120001-Lolu_CompanionReserve.mod");
    GameData* s=ou->gamedata.getData("8120002-Lolu_CompanionReserve.mod",SQUAD_TEMPLATE);
    GameData* pkg=ou->gamedata.getData(crPackage(),DIALOGUE_PACKAGE);
    const lektor<Character*>& list=roster(p);
    Character* c=NULL; unsigned count=0;
    for(unsigned i=0;i<list.size();++i) {
        if(list[i] && p->isObjectSelected(list[i])) { c=list[i];++count; }
    }
    report("CHECK faction=%p squad=%p package=%p selected=%u roster=%u tracked=%u",f,s,pkg,count,list.size(),(unsigned)memoryCR::count());
    if(!f || f->isPlayer || !s || !pkg){ report("STOP FCS missing or invalid");return; }
    if(count!=1 || !c || c->getFaction()!=p->getFaction() || !c->platoon || !c->ai || !c->ai->taskSystemAI || !c->dialogue){
        report("STOP select one ready member");return;
    }
    report("TARGET ptr=%p name=%s animal=%d squadSize=%d",c,c->getName().c_str(),c->isAnimal()!=NULL,c->platoon->getSquadSize());
    if(c->platoon->getSquadSize()<2){report("STOP last member of squad");return;}
    if(c->isDead() || c->isUnconcious() ||
       c->isBeingCarried() || c->isCarryingSomething || c->isInCombatMode(true,true)){
        report("STOP combat, carried or incapacitated");return;
    }
    bool speaker=false;
    for(unsigned j=0;j<list.size();++j){
        Character* a=list[j];
        if(!a || a==c || a->platoon!=c->platoon || a->isAnimal() || a->isDead() ||
           a->isUnconcious() || a->isBeingCarried()) continue;
        speaker=true;break;
    }
    if(!speaker){report("STOP need conscious humanoid in same squad");return;}

    if(approved && (approved!=(UINT_PTR)c || serial!=c->getHandle().serial || mode!=prompt.choice)){
        report("STOP changed selection or mode");return;
    }
    if(picked && (prompt.player!=(UINT_PTR)p || prompt.id!=(UINT_PTR)c || prompt.serial!=c->getHandle().serial || prompt.choice!=mode)){
        report("STOP selection changed during list");return;
    }
    picker::rows.clear();
    Host h=findHost(c,p->getFaction(),f,approved!=0 || picked);
    if(mode!=0 && !h.squad){
        const bool lost=picked || approved!=0;
        report("STOP %s mode=%d",lost?"host unavailable":"no eligible host",mode);
        ou->showPlayerAMessage(lost?crText(8):crText(9),false);
        return;
    }
    if(!approved){
        if(!gui || gui->hasModalMessage() || prompt.waiting || prompt.accepted)return;
        std::string name=c->getName();
        if(name.empty()){report("STOP unnamed");return;}
        for(size_t i=0;i<name.size();++i)if(name[i]=='#')name[i]=' ';
        if(!picked && picker::rows.size()>1){
            prompt.id=(UINT_PTR)c;prompt.player=(UINT_PTR)p;prompt.serial=c->getHandle().serial;prompt.choice=mode;
            picker::openList(name);return;
        }
        std::string question=std::string(crText(10))+name+(c->isAnimal()?crText(11):crText(12));
        prompt.host=(UINT_PTR)h.squad;prompt.fid=(UINT_PTR)h.faction;prompt.lead=(UINT_PTR)h.leader;
        prompt.leadSerial=h.leader?h.leader->getHandle().serial:0;
        prompt.choice=mode;prompt.allied=h.ally;
        if(h.squad){
            question+=crText(13);
            question+=h.ally?crText(14):crText(15);
            question+=h.faction->name+crText(16)+h.leader->getName();
            question+=crText(17);
            report("HOST faction=%s leader=%s ally=%d d2=%.1f",h.faction->name.c_str(),h.leader->getName().c_str(),h.ally,h.d2);
        }else{
            question+=crText(18);
            report("LOCAL mode=%d",mode);
        }
        question+=crText(19);
        for(size_t k=0;k<question.size();++k)if(question[k]=='#')question[k]=' ';
        prompt.id=reinterpret_cast<UINT_PTR>(c);
        prompt.player=reinterpret_cast<UINT_PTR>(p);
        prompt.serial=c->getHandle().serial;
        prompt.waiting=true;
        report("CONFIRM_KENSHI ptr=%p",c);
        gui->messageBox("Companion Reserve",question,6,true,
            new MyGUI::delegates::CMethodDelegate1<Confirm,int>(
                MyGUI::delegates::GetDelegateUnlink(&prompt),&prompt,&Confirm::reply));
        return;
    }
    ActivePlatoon* ap=h.squad;
    if(ap)f=h.faction;
    else{
        Platoon* dest=f->createNewEmptyActivePlatoon(s,true,c->getPosition());
        if(!dest || !dest->activePlatoon){report("STOP create failed");return;}
        ap=dest->activePlatoon;
    }

    p->unselectPlayerCharacter(c);
    report("SET_FACTION ptr=%p",c);
    c->setFaction(f,h.squad);
    if(c->platoon!=ap) {
        report("ADD_MEMBER dest=%p",ap);
        ap->addActiveObject(c);
    }
    if(c->getFaction()!=f || c->platoon!=ap || !c->ai || !c->ai->taskSystemAI || !c->dialogue){
        report("FAIL transfer incomplete - restore test save");return;
    }
    memoryCR::keep(ap->me);
    memoryCR::tag(c->dialogue,false,ap->me);
    memoryCR::capture(c);
    report("CR_MARK dialogue=%p persistent=%d",c->dialogue,(int)ap->me->isPersistentSquad());
    report("RESET_AI");
    // Existing platoons share their blackboard. Never rewrite their jobs.
    if(h.squad && c->ai->getPlatoon()!=ap->me)c->ai->setPlatoon(ap->me);
    Blackboard* bb=c->ai->getBlackboard();
    report("JOIN existing=%d aiMatch=%d",h.squad!=NULL,c->ai->getPlatoon()==ap->me);
    if(!h.squad && bb){
        bb->_flagCleared=true;
        bb->leaderJobs.clear(); bb->squadJobs.clear(); bb->squadJobs2.clear(); bb->slaveJobs.clear();
        bb->addPackages(s);
    }
    c->ai->taskSystemAI->clearPermajobs();
    c->ai->taskSystemAI->actions.clearAndDelete();
    c->ai->taskSystemAI->clearSlaveJobs();
    report("APPLY_DIALOGUE bb=%p",bb);
    Dialogue* dlg=c->dialogue;
    dlg->clearConversationList(EV_PLAYER_TALK_TO_ME);
    dlg->addDialoguePackage(pkg);
    report("DEPOSIT ptr=%p animal=%d talk=%d squad=%d",c,c->isAnimal()!=NULL,
        dlg->hasDialogueEvent(EV_PLAYER_TALK_TO_ME),ap->getSquadSize());
    lastCheck=GetTickCount();
}
// Panel attachment inspired by mxork/kenshi-JustDyeAlready, src/Ui.cpp (ab452e9).
static bool clicked=false;
void clickReserve(MyGUI::Widget*) {
    if(!prompt.waiting && !prompt.accepted && gui && !gui->hasModalMessage()) clicked=true;
}
// Adapted from mxork/kenshi-JustDyeAlready ab452e9 src/OptionsUi.cpp (GPLv3).
namespace crlayout {
const char* const OPEN_BUTTON="CRLayoutOpen";
const int initial[]={588,788,44,36};
const int low[]={0,0,20,15}, high[]={1000,1000,200,120};
const wchar_t* keys[]={L"Left",L"Top",L"Width",L"Height"};

int value[4];
wchar_t path[MAX_PATH]={0};
MyGUI::TextBox* caption[4];
MyGUI::ScrollBar* slider[4];
bool refreshing=false;
bool visible=true;
MyGUI::Button* showBox=NULL;
MyGUI::Button* modeButton=NULL;
void displayMode(){
 
 modeButton->setCaption(crText(24+mode));
}
void nextMode(MyGUI::Widget*){mode=(mode+1)%4;displayMode();}
void toggleDisplay(MyGUI::Widget*){
 visible=!visible;
 showBox->setStateSelected(visible);
 report("LAYOUT visible=%d",(int)visible);
}
void load(){
 DWORD n=GetEnvironmentVariableW(L"LOCALAPPDATA",path,MAX_PATH);
 if(n && n<MAX_PATH-32) wcscat_s(path,MAX_PATH,L"\\CompanionReserve.ini");
 else path[0]=0;
 mode=path[0]?int(GetPrivateProfileIntW(L"Reserve",L"Mode",3,path)):3;
 if(mode<0 || mode>3)mode=3;
 visible=!path[0] || GetPrivateProfileIntW(L"Button",L"ShowButton",1,path)!=0;
 for(int i=0;i<4;++i){
    int v=path[0]?(int)GetPrivateProfileIntW(L"Button",keys[i],initial[i],path):initial[i];
    value[i]=std::max(low[i],std::min(high[i],v));
 }
}
void showValues(){
 for(int i=0;i<4;++i){
    char text[128];sprintf_s(text,sizeof(text),"%s   %.1f%%",crText(20+i),value[i]/10.0);
    caption[i]->setCaption(text);
 }
}
void save(){
 const wchar_t* values[]={L"0",L"1",L"2",L"3"};
 bool ok=path[0] && WritePrivateProfileStringW(L"Button",L"ShowButton",visible?L"1":L"0",path);
 if(!path[0] || !WritePrivateProfileStringW(L"Reserve",L"Mode",values[mode],path))ok=false;
 for(int i=0;i<4;++i){
    wchar_t text[20];swprintf_s(text,20,L"%d",value[i]);
    if(!path[0] || !WritePrivateProfileStringW(L"Button",keys[i],text,path)) ok=false;
 }
 if(!ok)report("LAYOUT save failed");
}
void change(MyGUI::ScrollBar* sender,size_t pos){
 if(refreshing)return;
 for(int i=0;i<4;++i)if(slider[i]==sender){
    value[i]=std::min(high[i],low[i]+(int)pos);
    showValues();return;
 }
}
void resetLayout(MyGUI::Widget*){
 refreshing=true;mode=3;displayMode();visible=true;showBox->setStateSelected(true);
 for(int i=0;i<4;++i){value[i]=initial[i];slider[i]->setScrollPosition(value[i]-low[i]);}
 refreshing=false;showValues();
}
MyGUI::Window* current(){
 MyGUI::Widget* w=MyGUI::Gui::getInstance().findWidgetT("CRLayoutWindow",false);
 return w?w->castType<MyGUI::Window>(false):NULL;
}
void done(MyGUI::Widget*){
 save();MyGUI::Window* w=current();if(w)w->setVisible(false);
}
void closePanel(MyGUI::Window* w,const std::string& action){
 if(action=="close"){save();w->setVisible(false);}
}
void onOpen(MyGUI::Widget*){
 MyGUI::Window* w=current();
 if(!w){
  w=MyGUI::Gui::getInstance().createWidgetReal<MyGUI::Window>("Kenshi_WindowCX",0.32f,0.19f,0.36f,0.53f,MyGUI::Align::Center,"Window","CRLayoutWindow");
  w->setCaption("Companion Reserve");
  w->eventWindowButtonPressed+=MyGUI::newDelegate(closePanel);
  MyGUI::Widget* client=w->getClientWidget();
  MyGUI::TextBox* label=client->createWidgetReal<MyGUI::TextBox>("Kenshi_GenericTextBoxFlat",0.05f,0.016f,0.79f,0.08f,MyGUI::Align::Default,"CRShowLabel");
  label->setCaption(crText(28));label->setFontHeight(16);
  showBox=client->createWidgetReal<MyGUI::Button>("Kenshi_TickBoxSkin",0.88f,0.018f,0.065f,0.073f,MyGUI::Align::Default,"CRShowButton");
  showBox->setStateSelected(visible);
  modeButton=client->createWidgetReal<MyGUI::Button>("Kenshi_Button1",0.05f,0.101f,0.9f,0.098f,MyGUI::Align::Default,"CRHostMode");
  modeButton->eventMouseButtonClick+=MyGUI::newDelegate(nextMode);
  displayMode();
  showBox->eventMouseButtonClick+=MyGUI::newDelegate(toggleDisplay);
  for(int i=0;i<4;++i){
   float y=0.215f+i*0.155f;
   std::string id="CRSlider";id+=char('0'+i);
   caption[i]=client->createWidgetReal<MyGUI::TextBox>("Kenshi_GenericTextBoxFlat",0.05f,y,0.90f,0.068f,MyGUI::Align::Default,id+"Label");
   caption[i]->setFontHeight(16);
   slider[i]=client->createWidgetReal<MyGUI::ScrollBar>("Kenshi_ScrollBar",0.05f,y+0.072f,0.90f,0.062f,MyGUI::Align::Default,id);
   slider[i]->setScrollRange(high[i]-low[i]+1);
   slider[i]->setScrollPosition(value[i]-low[i]);
   slider[i]->eventScrollChangePosition+=MyGUI::newDelegate(change);
  }
  MyGUI::Button* reset=client->createWidgetReal<MyGUI::Button>("Kenshi_Button1",0.05f,0.845f,0.43f,0.12f,MyGUI::Align::Default,"CRDefaults");
  reset->setCaption(crText(29));reset->eventMouseButtonClick+=MyGUI::newDelegate(resetLayout);
  MyGUI::Button* apply=client->createWidgetReal<MyGUI::Button>("Kenshi_Button1",0.52f,0.845f,0.43f,0.12f,MyGUI::Align::Default,"CRSave");
  apply->setCaption(crText(30));apply->eventMouseButtonClick+=MyGUI::newDelegate(done);
 }
 showValues();w->setVisible(true);MyGUI::LayerManager::getInstance().upLayerItem(w);
}
    void placeOpenButton(MyGUI::Widget* button)
    {
        MyGUI::Widget* tab = button->getParent();
        if (!tab)
            return;
        MyGUI::IntCoord at = button->getCoord();
        const int pitch = tab->getHeight() * 6 / 100;
        for (int slot = 0; slot < 15; ++slot)
        {
            at.top = tab->getHeight() * 2 / 100 + slot * pitch;
            bool free = true;
            for (size_t i = 0; free && i < tab->getChildCount(); ++i)
            {
                MyGUI::Widget* other = tab->getChildAt(i);
                if (other == button || !other->getVisible()
                    || !other->castType<MyGUI::Button>(false))
                    continue;
                MyGUI::IntCoord o = other->getCoord();
                free = at.left + at.width <= o.left || o.left + o.width <= at.left
                    || at.top + at.height <= o.top || o.top + o.height <= at.top;
            }
            if (free)
            {
                button->setPosition(at.left, at.top);
                report("LAYOUT slot=%d",slot);
                return;
            }
        }
    }

    // Mods whose hooks run after ours add their buttons later, so look again on
    // the next frame.
    bool s_placeAgain = false;

    void onFrame(float)
    {
        if (!s_placeAgain)
            return;
        s_placeAgain = false;
        if (MyGUI::Widget* button = MyGUI::Gui::getInstance().findWidgetT(OPEN_BUTTON, false))
            placeOpenButton(button);
    }

    // whether a tab's panel is the game's mod list (its name is not translated)
    bool sehIsModsPanel(DatapanelGUI* panel)
    {
        __try { return panel && std::strcmp(panel->panelName.c_str(), "Active_Mods") == 0; }
        __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
    }

    // Other mods may add tabs after MODS, so it is found by its panel. -1 if none.
    int modsTabIndex(MyGUI::TabControl* tabs)
    {
        for (size_t i = 0; i < tabs->getItemCount(); ++i)
        {
            DatapanelGUI** panel = tabs->getItemDataAt<DatapanelGUI*>(i, false);
            if (panel && sehIsModsPanel(*panel))
                return static_cast<int>(i);
        }
        return -1;
    }

    void (*create_orig)(OptionsWindow*);
    void create_hook(OptionsWindow* self)
    {
        create_orig(self);

        MyGUI::TabControl* tabs = self->tabs;
        const int count = tabs ? static_cast<int>(tabs->getItemCount()) : 0;
        const int mods = count ? modsTabIndex(tabs) : -1;
        report("LAYOUT tab=%d",mods);
        if (count == 0 || mods < 0)
            return;
        // the last tab if the MODS panel is not found
        MyGUI::TabItem* modsTab = tabs->getItemAt(mods >= 0 ? mods : count - 1);
        if (modsTab->findWidget(OPEN_BUTTON))
            return;
        // the height is chosen by placeOpenButton
        MyGUI::Button* button = modsTab->createWidgetReal<MyGUI::Button>("Kenshi_Button1",
            0.7f, 0.14f, 0.25f, 0.05f, MyGUI::Align::Top | MyGUI::Align::Left, OPEN_BUTTON);
        button->setCaption(crText(31));
        button->eventMouseButtonClick += MyGUI::newDelegate(onOpen);
        placeOpenButton(button);

        static bool listening = false;
        if (!listening)
        {
            MyGUI::Gui::getInstance().eventFrameStart += MyGUI::newDelegate(onFrame);
            listening = true;
        }
        s_placeAgain = true;
    }
}


namespace directoryCR {
using memoryCR::Entry;
const char* label(int k){
 static const char* const t[9][8]={
 {"\344\270\200\350\246\247","\351\240\220\343\201\221\343\201\246\343\201\204\343\202\213\344\273\262\351\226\223","\347\217\276\345\234\250\345\234\260","\346\216\250\345\256\232\344\275\215\347\275\256","\346\216\250\345\256\232\344\275\215\347\275\256","\351\240\220\343\201\221\343\201\246\343\201\204\343\202\213\344\273\262\351\226\223\343\201\257\343\201\204\343\201\276\343\201\233\343\202\223","\351\226\211\343\201\230\343\202\213","\345\213\225\347\211\251"},
 {"List","Reserved companions","Current","\105\163\164\151\155\141\164\145\144\040\154\157\143\141\164\151\157\156","\105\163\164\151\155\141\164\145\144\040\154\157\143\141\164\151\157\156","No companions in reserve","Close","Animal"},
 {"\345\210\227\350\241\250","\345\257\204\346\224\276\347\232\204\345\220\214\344\274\264","\345\275\223\345\211\215\344\275\215\347\275\256","\344\274\260\350\256\241\344\275\215\347\275\256","\344\274\260\350\256\241\344\275\215\347\275\256","\346\262\241\346\234\211\345\257\204\346\224\276\347\232\204\345\220\214\344\274\264","\345\205\263\351\227\255","\345\212\250\347\211\251"},
 {"Liste","Abgegebene Gef\303\244hrten","Aktuell","\107\145\163\143\150\303\244\164\172\164\145\040\120\157\163\151\164\151\157\156","\107\145\163\143\150\303\244\164\172\164\145\040\120\157\163\151\164\151\157\156","Keine Gef\303\244hrten in Reserve","Schlie\303\237en","Tier"},
 {"Liste","Compagnons en r\303\251serve","Position","\120\157\163\151\164\151\157\156\040\145\163\164\151\155\303\251\145","\120\157\163\151\164\151\157\156\040\145\163\164\151\155\303\251\145","Aucun compagnon en r\303\251serve","Fermer","Animal"},
 {"\320\241\320\277\320\270\321\201\320\276\320\272","\320\241\320\277\321\203\321\202\320\275\320\270\320\272\320\270 \320\262 \321\200\320\265\320\267\320\265\321\200\320\262\320\265","\320\241\320\265\320\271\321\207\320\260\321\201","\320\237\321\200\320\270\320\274\320\265\321\200\320\275\320\276\320\265\040\320\274\320\265\321\201\321\202\320\276","\320\237\321\200\320\270\320\274\320\265\321\200\320\275\320\276\320\265\040\320\274\320\265\321\201\321\202\320\276","\320\222 \321\200\320\265\320\267\320\265\321\200\320\262\320\265 \320\275\320\270\320\272\320\276\320\263\320\276 \320\275\320\265\321\202","\320\227\320\260\320\272\321\200\321\213\321\202\321\214","\320\226\320\270\320\262\320\276\321\202\320\275\320\276\320\265"},
 {"Lista","Companheiros em reserva","Atual","\120\157\163\151\303\247\303\243\157\040\145\163\164\151\155\141\144\141","\120\157\163\151\303\247\303\243\157\040\145\163\164\151\155\141\144\141","Nenhum companheiro em reserva","Fechar","Animal"},
 {"Lista","Compa\303\261eros en reserva","Actual","\120\157\163\151\143\151\303\263\156\040\145\163\164\151\155\141\144\141","\120\157\163\151\143\151\303\263\156\040\145\163\164\151\155\141\144\141","Sin compa\303\261eros en reserva","Cerrar","Animal"},
 {"\353\252\251\353\241\235","\353\247\241\352\270\264 \353\217\231\353\243\214","\355\230\204\354\236\254 \354\234\204\354\271\230","\354\266\224\354\240\225\040\354\234\204\354\271\230","\354\266\224\354\240\225\040\354\234\204\354\271\230","\353\247\241\352\270\264 \353\217\231\353\243\214\352\260\200 \354\227\206\354\212\265\353\213\210\353\213\244","\353\213\253\352\270\260","\353\217\231\353\254\274"}};
 return t[crLanguage()][k];
}
const unsigned page=5;
unsigned first=0;
bool requested=false,opened=false,dirty=false;
DWORD refreshed=0;
MyGUI::TextBox *lines[page*2],*heading;
MyGUI::Button *back,*next;
MyGUI::Window* window(){
 MyGUI::Widget* w=MyGUI::Gui::getInstance().findWidgetT("CRDirectory",false);
 return w?w->castType<MyGUI::Window>(false):NULL;
}
void hide(){
 if(opened){MyGUI::Window* w=window();if(w)w->setVisible(false);}
 opened=false;
}
void closeWindow(MyGUI::Window*,const std::string& id){if(id=="close")hide();}
void turn(MyGUI::Widget* b){
 if(b==back && first>=page)first-=page;
 else if(b==next)first+=page;
 else {hide();return;}
 dirty=true;
}
void request(MyGUI::Widget*){requested=true;}
MyGUI::Button* control(MyGUI::Widget* c,float x,const char* id,const char* title){
 MyGUI::Button* b=c->createWidgetReal<MyGUI::Button>("Kenshi_Button1",x,0.875f,0.26f,0.095f,MyGUI::Align::Default,id);
 b->setCaption(title);b->eventMouseButtonClick+=MyGUI::newDelegate(turn);return b;
}
void show(){
 MyGUI::Window* w=window();
 if(!w){
  w=MyGUI::Gui::getInstance().createWidgetReal<MyGUI::Window>("Kenshi_WindowCX",0.18f,0.15f,0.64f,0.70f,MyGUI::Align::Center,"Window","CRDirectory");
  w->eventWindowButtonPressed+=MyGUI::newDelegate(closeWindow);
  MyGUI::Widget* c=w->getClientWidget();
  heading=c->createWidgetReal<MyGUI::TextBox>("Kenshi_GenericTextBoxFlat",0.04f,0.01f,0.92f,0.075f,MyGUI::Align::Default,"CRDirTitle");
  heading->setFontHeight(16);
  for(unsigned i=0;i<page*2;++i){
   lines[i]=c->createWidgetReal<MyGUI::TextBox>("Kenshi_GenericTextBoxFlat",0.04f,0.09f+(i/2)*0.156f+(i%2)*0.066f,0.92f,0.068f,MyGUI::Align::Default,std::string("CRDirLine")+char('0'+i));
   lines[i]->setFontHeight(i%2?14:16);
  }
  back=control(c,0.04f,"CRDirPrev",crText(4));
  next=control(c,0.70f,"CRDirNext",crText(5));
  control(c,0.37f,"CRDirClose",label(6));
 }
 first=0;opened=dirty=true;
 w->setCaption(label(1));w->setVisible(true);MyGUI::LayerManager::getInstance().upLayerItem(w);
}
// Only use a unique match. Never retain an engine pointer after refresh.
bool estimate(Entry& e){
 if(e.squad.empty()||!ou->factionMgr)return false;
 const lektor<Faction*>* all=ou->factionMgr->getAllFactions();
 if(!all)return false;
 Platoon* found=NULL;
 for(unsigned i=0;i<all->size();++i){
  Faction* f=(*all)[i];if(!f||f->name!=e.faction||f->isPlayer)continue;
  const lektor<Platoon*>* group=f->getUnloadedPlatoons();if(!group)continue;
  for(unsigned j=0;j<group->size();++j){
   Platoon* pl=(*group)[j];
   if(!pl||pl->isDead||pl->activePlatoon||pl->getPlatoonStringID()!=e.squad)continue;
   if(found)return false;
   found=pl;
  }
 }
 if(!found)return false;
 Ogre::Vector3 v=found->getPosition();
 if(!memoryCR::valid(v.x,v.z)||(!v.x&&!v.z))return false;
 e.x=v.x;e.z=v.z;return true;
}
std::string location(const Entry& e,int status){
 char coords[96];sprintf_s(coords,sizeof(coords),"   X %.0f   Z %.0f",e.x,e.z);
 std::string text=std::string("    [")+label(status)+"]"+coords;
 if(shou && shou->townList){
  Ogre::Vector3 v(e.x,0.0f,e.z);
  TownBase* t=shou->townList->getNearest(v,NULL,NULL);
  if(t && t->isDiscovered() && !t->getName().empty()){
   Ogre::Vector3 a=t->getPosition();
   double dx=e.x-a.x,dz=e.z-a.z;
   char buf[96];sprintf_s(buf,sizeof(buf),"  (%.0f,  dX %+.0f  dZ %+.0f)",sqrt(dx*dx+dz*dz),dx,dz);
   text+="   /   "+t->getName()+buf;
  }
 }
 return text;
}
void caption(MyGUI::TextBox* box,std::string s){
 std::replace(s.begin(),s.end(),'#',' ');box->setCaption(s);
}
void update(){
 if(requested){
  requested=false;
  if(opened)hide();
  else if(!gui->hasModalMessage()){picker::cancel(NULL);show();}
 }
 if(!opened)return;
 DWORD now=GetTickCount();
 if(!dirty && now-refreshed<1500)return;
 if(!window()){opened=false;return;}
 refreshed=now;
 std::vector<Entry> rows;
 unsigned n;
 {
  memoryCR::Lock l;
  n=(unsigned)memoryCR::entries.size();
  if(first>=n)first=n?((n-1)/page)*page:0;
  unsigned k=0;
  for(auto it=memoryCR::entries.begin();it!=memoryCR::entries.end() && rows.size()<page;++it)
   if(k++>=first)rows.push_back(it->second);
 }
 char buf[96];sprintf_s(buf,sizeof(buf),"  %u      |      %u / %u",n,first/page+1,(n+page-1)/page);
 heading->setCaption(n?std::string(label(1))+buf:std::string(label(5)));
 back->setVisible(first>0);next->setVisible(first+page<n);
 if(dirty)report("CR_LIST count=%u page=%u",n,first/page+1);
 for(unsigned j=0;j<page;++j){
  lines[j*2]->setVisible(j<rows.size());lines[j*2+1]->setVisible(j<rows.size());
  if(j>=rows.size())continue;
  Entry& e=rows[j];
  int status=e.live && now-e.seen<=2000?2:estimate(e)?3:4;
  std::string name=e.name;
  if(e.animal)name+=std::string(" [")+label(7)+"]";
  name+="     /     "+e.faction;
  if(!e.leader.empty())name+="     /     "+e.leader;
  caption(lines[j*2],name);
  std::string where=location(e,status);caption(lines[j*2+1],where);
  if(dirty)report("CR_POSITION name=%s source=%d %s",e.name.c_str(),status,where.c_str());
 }
 dirty=false;
}
}

namespace mapCR {
typedef void (*Update)(MapScreen*);
Update original=NULL;
bool enabled=true,dirty=true;
unsigned slots=0;
DWORD last=0;
int lastWidth=0,lastHeight=0;
float zoom=0;
struct Pin {
 memoryCR::Entry e;
 int source;
};
std::vector<Pin> pins;
void toggle(MyGUI::Widget*){
 enabled=!enabled;dirty=true;
 if(crlayout::path[0])WritePrivateProfileStringW(L"Map",L"ShowReserve",enabled?L"1":L"0",crlayout::path);
 report("CR_MAP_TOGGLE enabled=%d",enabled);
}
struct Rect { int x,y; };
int place(std::vector<Rect>& used,int x,int y,int width,int height){
 int below=std::max(0,std::min(height-24,y-12));
 for(int step=0;step<=height/23+1;++step){
  int trial=below+((step+1)/2)*(step%2?23:-23);
  if(trial<0||trial+24>height)continue;
  bool freeRow=true;
  for(size_t i=0;i<used.size();++i)
   if(abs(used[i].x-x)<width && abs(used[i].y-trial)<23){freeRow=false;break;}
  if(freeRow){Rect r={x,trial};used.push_back(r);return trial;}
 }
 return below;
}
std::string ident(unsigned i,int part){
 char s[48];sprintf_s(s,sizeof(s),"LoluCRPin_%u_%d",i,part);return s;
}
void draw(MyGUI::Widget* parent,unsigned i,int part,int x,int y,int w,const std::string& text){
 std::string id=ident(i,part);
 MyGUI::Widget* item=parent->findWidget(id);
 MyGUI::TextBox* b=item?item->castType<MyGUI::TextBox>(false):NULL;
 if(!b){
  b=parent->createWidget<MyGUI::TextBox>("Kenshi_GenericTextBoxFlat",x,y,w,24,MyGUI::Align::Default,id);
  if(!b)return;
  b->setNeedMouseFocus(false);
  b->setFontHeight(part<2?22:15);
  if(part<2)b->setTextAlign(MyGUI::Align::Center);else b->setTextAlign(MyGUI::Align::Left|MyGUI::Align::VCenter);
 }
 b->setCoord(x,y,w,24);b->setCaption(text);b->setVisible(true);
}
void refreshPins(){
 pins.clear();
 {
  memoryCR::Lock l;
  for(auto it=memoryCR::entries.begin();it!=memoryCR::entries.end();++it){
   Pin p;p.e=it->second;p.source=4;pins.push_back(p);
  }
 }
 DWORD now=GetTickCount();
 for(size_t i=0;i<pins.size();++i){
  Pin& p=pins[i];
  p.source=p.e.live && now-p.e.seen<=2000?2:directoryCR::estimate(p.e)?3:4;
 }
}
void update(MapScreen* m){
 original(m);
 if(!m||!m->mainWidget||!m->mapImage||!m->getVisible()||!ou||ou->isLoadingFromASaveGame())return;
 MyGUI::Widget* root=m->mainWidget;
 MyGUI::Widget* canvas=m->mapMarkerMovement?m->mapMarkerMovement->getParent():m->mapImage;
 if(!canvas)return;
 MyGUI::IntSize view=root->getSize(),size=canvas->getSize();
 if(view.width<240||view.height<80||size.width<40||size.height<40)return;
 const std::string id="LoluCRMapSwitch";
 MyGUI::Widget* old=root->findWidget(id);
 MyGUI::Button* button=old?old->castType<MyGUI::Button>(false):NULL;
 if(!button){
  button=root->createWidget<MyGUI::Button>("Kenshi_Button1",12,12,220,30,MyGUI::Align::Default,id);
  if(!button)return;
  button->eventMouseButtonClick+=MyGUI::newDelegate(toggle);
  button->setFontHeight(14);dirty=true;
  report("CR_MAP_CREATED viewport=%dx%d canvas=%dx%d",view.width,view.height,size.width,size.height);
 }
 DWORD now=GetTickCount();
 bool trace=dirty || zoom!=m->zoomValueCurrent;
 if(!trace && lastWidth==size.width && lastHeight==size.height && now-last<650)return;
 dirty=false;lastWidth=size.width;lastHeight=size.height;zoom=m->zoomValueCurrent;
 if(enabled && (now-last>=650 || pins.empty() || trace)){refreshPins();last=now;}
 if(!enabled){pins.clear();last=now;}
 static const char* const title[]={"\351\240\220\343\201\221\343\201\237\344\273\262\351\226\223","Reserve","\345\257\204\346\224\276\345\220\214\344\274\264","Reserve","R\303\251serve","\320\240\320\265\320\267\320\265\321\200\320\262","Reserva","Reserva","\353\247\241\352\270\264 \353\217\231\353\243\214"};
 button->setCaption(std::string(title[crLanguage()])+(enabled?"  [ON]":"  [OFF]"));
 button->setStateSelected(enabled);
 if(trace)report("CR_MAP enabled=%d count=%u zoom=%.3f canvas=%dx%d",enabled,(unsigned)pins.size(),zoom,size.width,size.height);
 unsigned count=0;
 std::vector<Rect> used;
 for(size_t i=0;i<pins.size();++i){
  const Pin& p=pins[i];
  auto pos=m->worldToMapCoords(Ogre::Vector3(p.e.x,0.0f,p.e.z));
  int x=pos.left,y=pos.top;
  if(trace && i<12)report("CR_PIN name=%s source=%d x=%.0f z=%.0f pixel=%d,%d",p.e.name.c_str(),p.source,p.e.x,p.e.z,x,y);
  if(x<0||y<0||x>=size.width||y>=size.height)continue;
  std::string name=p.e.name;
  std::replace(name.begin(),name.end(),'#',' ');
  name+="  ["+std::string(directoryCR::label(p.source))+"]";
  const char* color=p.source==2?"#65FFDE":"#FFD56B";
  int width=std::min(236,size.width);
  int left=x+13+width<=size.width?x+13:std::max(0,x-13-width);
  int top=place(used,left,y,width,size.height);
  draw(canvas,count,0,x-11,y-11,24,"#101010+");
  draw(canvas,count,1,x-12,y-12,24,std::string(color)+"+");
  draw(canvas,count,2,left+1,top+1,width,"#101010"+name);
  draw(canvas,count,3,left,top,width,std::string(color)+name);
  ++count;
 }
 for(unsigned i=count;i<slots;++i)for(int part=0;part<4;++part){
  MyGUI::Widget* w=canvas->findWidget(ident(i,part));if(w)w->setVisible(false);
 }
 slots=count;
}
void install(){
 enabled=!crlayout::path[0]||GetPrivateProfileIntW(L"Map",L"ShowReserve",1,crlayout::path)!=0;
 memoryCR::hook(KenshiLib::GetRealAddress(&MapScreen::update),&update,&original,"mapUpdate");
}
}

void syncButton(){
    if(!gui->mainbar || !gui->mainbar->portraitsTabPanel)return;
    MyGUI::Widget* panel=gui->mainbar->portraitsTabPanel;
    MyGUI::Widget* host=panel->getParent();
    if(!host)return;
    const std::string id="Lolu_CompanionReserve_Deposit";
    MyGUI::Widget* w=host->findWidget(id);
    const std::string listId="Lolu_CR_List";
    MyGUI::Widget* listButton=host->findWidget(listId);
    const MyGUI::IntSize sz=host->getSize();
    if(!crlayout::visible || !panel->getVisible() || sz.width<320 || sz.height<200){
        if(w)w->setVisible(false);
        if(listButton)listButton->setVisible(false);
        return;
    }
    int width=std::max(60,sz.width*crlayout::value[2]/1000);
    int height=std::max(24,sz.height*crlayout::value[3]/1000);
    int x=std::min(sz.width-width,sz.width*crlayout::value[0]/1000);
    int y=std::min(sz.height-height,sz.height*crlayout::value[1]/1000);
    if(!w){
        MyGUI::Button* b=host->createWidget<MyGUI::Button>("Kenshi_Button1",x,y,width,height,MyGUI::Align::Default,id);
        if(!b)return;
        b->setCaption(crText(32));
        b->setFontHeight(14);
        b->eventMouseButtonClick += MyGUI::newDelegate(clickReserve);
        report("BUTTON_CREATED x=%d y=%d",x,y);
        w=b;
    }
    int lx=x>=width+4?x-width-4:x+width+4;
    if(!listButton){
        MyGUI::Button* b=host->createWidget<MyGUI::Button>("Kenshi_Button1",lx,y,width,height,MyGUI::Align::Default,listId);
        if(b){
            b->setCaption(directoryCR::label(0));b->setFontHeight(14);
            b->eventMouseButtonClick+=MyGUI::newDelegate(directoryCR::request);
            listButton=b;
        }
    }
    if(listButton){listButton->setCoord(lx,y,width,height);listButton->setVisible(true);}
    w->setCoord(x,y,width,height);
    w->setVisible(true);
}
void onTick(PlayerInterface* p) {
    tickOriginal(p);
    if(!p || !ou || ou->player!=p || !gui) return;
    syncButton();
    const bool fromButton=clicked;clicked=false;
    if(prompt.waiting || prompt.accepted){

        if(gui->hasModalMessage())return;
        bool ok=prompt.accepted && prompt.player==reinterpret_cast<UINT_PTR>(p);
        prompt.waiting=false;prompt.accepted=false;
        if(ok)deposit(p,prompt.id,prompt.serial);
        else report("CANCEL closed or changed player");
        return;
    }
    if(picker::chosen){
        picker::chosen=false;
        if(!gui->hasModalMessage())deposit(p,0,0,true);
        return;
    }
    DWORD now=GetTickCount();
    if(now-lastCheck>=500){lastCheck=now;memoryCR::service(p);}
    if(ou->isLoadingFromASaveGame()){directoryCR::requested=false;directoryCR::hide();return;}
    directoryCR::update();
    if(fromButton && !gui->hasModalMessage()){
        directoryCR::hide();
        picker::cancel(NULL);
        report("BUTTON_CLICK");
        deposit(p);
    }

}
}
__declspec(dllexport) void startPlugin(){
    DWORD n=GetTempPathW(MAX_PATH,logfile);
    if(!n || n>=MAX_PATH-32) logfile[0]=0;
    wcscat_s(logfile,MAX_PATH,L"CompanionReserve.log");
    report("START Lolu_CompanionReserve 0.0.17");
    memoryCR::install();
    intptr_t addr=KenshiLib::GetRealAddress(&PlayerInterface::update);
    if(!addr || KenshiLib::SUCCESS!=KenshiLib::AddHook(addr,(void*)&onTick,&tickOriginal))
        report("FAIL PlayerInterface::update hook");
    else report("HOOK_OK");
    crlayout::load();
    mapCR::install();
    intptr_t opt=KenshiLib::GetRealAddress(&OptionsWindow::create);
    if(!opt || KenshiLib::SUCCESS!=KenshiLib::AddHook(opt,(void*)&crlayout::create_hook,&crlayout::create_orig))
        { crlayout::visible=true; report("LAYOUT options hook unavailable; showing button"); }
}
