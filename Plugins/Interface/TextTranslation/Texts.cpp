// The table was made from the Korean string literals of rodecomp's source that reach TextContext: captions, labels
// and chat lines. Left out on purpose:
// - file and sprite names;
// - the labels a window only starts with: the settings window, the casting information window and the package item
//   box set Korean texts in OnCreate and replace every one from msgstringtable in OnInit, before anything is drawn;
// - texts of Windows message boxes (MessageBoxA never passes through TextContext);
// - the texts of Korea-only services (billing, Stove, Hangame).
// A translation is kept about as short as the Korean text: the game lays its windows out for that width.
#include "Texts.h"

namespace texts {
  const BuiltIn kBuiltIn[] = {
    // Caption of the game's message boxes: UIWindowMgr::Confirm's callers pass it, UIMessageBox::Paint draws it.
    {"메시지", {u8"Mensagem", u8"Message"}},
    {"메세지", {u8"Mensagem", u8"Message"}},

    // Equipment properties window's tabs (UIEquipmentPropertiesWnd.cpp).
    {"전체", {u8"Todos", u8"All"}},
    {"스탯", {u8"Atributos", u8"Stats"}},
    {"어빌", {u8"Aptidão", u8"Ability"}},
    {"전투", {u8"Combate", u8"Combat"}},
    {"속성", {u8"Elemento", u8"Element"}},
    {"종족", {u8"Raça", u8"Race"}},
    {"스킬", {u8"Habilidade", u8"Skill"}},
    {"특수", {u8"Especial", u8"Special"}},

    // Player report window (UIMacroReport.cpp, UIMacroUserInfoWnd.cpp).
    {"유저 신고", {u8"Denunciar jogador", u8"Report Player"}},
    {"신고 내용을 입력하세요.", {u8"Descreva a denúncia.", u8"Describe your report."}},
    {"불법 프로그램 의심 신고", {u8"Suspeita de programa ilegal", u8"Suspected illegal program"}},
    {"버그 및 시스템 악용", {u8"Abuso de bug ou do sistema", u8"Bug or system abuse"}},
    {"기능 악용 시 제재를 받을 수 있습니다.", {u8"O mau uso desta função pode ser punido.", u8"Misuse of this feature may be punished."}},
    {"%d번 %s", {u8"Nº %1 %2", u8"No. %1 %2"}},

    // Close button of the notice window (UIMessageBox.cpp).
    {"닫기", {u8"Fechar", u8"Close"}},

    // Rune system (UIRuneSystemWnd.cpp).
    {"룬타블렛-룬도감", {u8"Tábua rúnica - Catálogo", u8"Rune Tablet - Rune Book"}},
    {"수집 현황", {u8"Coleção", u8"Collection"}},
    {"수집률", {u8"Coletado", u8"Collected"}},
    {"보상을 지급 받으시겠습니까?", {u8"Deseja receber a recompensa?", u8"Receive the reward?"}},
    {"%s의 룬 조각", {u8"Fragmento de runa: %1", u8"%1 Rune Fragment"}},

    // A pet egg's description (UIChooseSellBuyWnd.cpp) and the pet's states (CSession::GetPetHungryStateString,
    // GetPetFriendlyStateString), which the first lines end with.
    {"이름 변경됨", {u8"Nome alterado", u8"Name changed"}},
    {"이름 변경되지않음", {u8"Nome não alterado", u8"Name not changed"}},
    {"레벨 : %d", {u8"Nível : %1", u8"Level : %1"}},
    {"만복도 : %s", {u8"Fome : %1", u8"Hunger : %1"}},
    {"친밀도 : %s", {u8"Lealdade : %1", u8"Intimacy : %1"}},
    {"악세사리 : 장착됨", {u8"Acessório : equipado", u8"Accessory : equipped"}},
    {"악세사리 : 장착안됨", {u8"Acessório : nenhum", u8"Accessory : none"}},
    {"배고픔", {u8"Faminto", u8"Very Hungry"}},
    {"출출함", {u8"Com fome", u8"Hungry"}},
    {"보통", {u8"Normal", u8"Normal"}},  // the middle state of both
    {"배부름", {u8"Satisfeito", u8"Satisfied"}},
    {"아주 배부름", {u8"Cheio", u8"Stuffed"}},
    {"서먹서먹함", {u8"Estranho", u8"Awkward"}},
    {"어색함", {u8"Tímido", u8"Shy"}},
    {"친함", {u8"Cordial", u8"Cordial"}},
    {"절친함", {u8"Leal", u8"Loyal"}},
    {"저는 모릅니다아아아.", {u8"Eu não seeei.", u8"I don't knooow."}},
    {"%d개", {u8"%1 un.", u8"%1 pcs"}},  // pet evolution window, a material's count

    // Other windows.
    {"카트 해제", {u8"Remover carrinho", u8"Remove Cart"}},
    {"임시", {u8"Temporário", u8"Temporary"}},
    {"서브창고", {u8"Armazém secundário", u8"Sub Storage"}},
    {"없음", {u8"Nenhum", u8"None"}},
    {"염색제거", {u8"Remover tintura", u8"Remove Dye"}},
    {"용병", {u8"Mercenário", u8"Mercenary"}},
    {"Total : %s 캐시", {u8"Total : %1 Cash", u8"Total : %1 Cash"}},

    // Chat lines.
    {"책이 없습니다", {u8"Não há livro.", u8"There is no book."}},
    {"확률 로그 시작", {u8"Registro de probabilidades iniciado", u8"Probability log started"}},
    {"확률 로그 끝", {u8"Registro de probabilidades encerrado", u8"Probability log ended"}},
    {"한 번에 10개 이상 구매 할 수 없습니다.", {u8"Não é possível comprar 10 ou mais de uma vez.", u8"You cannot buy 10 or more at once."}},
    {"채팅 로그 삭제 성공", {u8"Registro de chat apagado.", u8"Chat log deleted."}},
    {"채팅 로그 삭제 실패 : 채팅 금지를 준 기록이 없습니다.",
     {u8"Registro de chat não apagado: não há registro de proibição de chat.", u8"Chat log not deleted: there is no record of a chat ban."}},
    {"채팅 로그 삭제 안함 : 마이너스 된 시간이 기존의 채팅 금지 시간보다 짧습니다.",
     {u8"Registro de chat mantido: o tempo descontado é menor que o da proibição de chat atual.",
      u8"Chat log kept: the time taken off is shorter than the current chat ban."}},
    {"%d 시간이 경과했습니다.", {u8"Você está jogando há %1 hora(s).", u8"You have been playing for %1 hour(s)."}},
    {"과도한 게임이용은 정상적인 일상생활에 지장을 줄 수 있습니다.",
     {u8"Jogar em excesso pode atrapalhar o seu dia a dia.", u8"Excessive gaming can interfere with your everyday life."}},
  };

  const int kBuiltInCount = static_cast<int>(sizeof(kBuiltIn) / sizeof(kBuiltIn[0]));
}
