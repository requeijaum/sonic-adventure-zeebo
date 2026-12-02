#!/usr/bin/env python3
"""Compila as tabelas binarias de localizacao PT-BR, Ingles e Espanhol (ptbr.ztx, en.ztx, es.ztx).

Uso:
  python3 ports/zeebo/tools/gen_ptbr.py <REPO_ROOT> [OUT_DIR_OR_PTBR_ZTX]

Formato binario ZLOC v1 ('ZLOC' 0x434F4C5A LE):
  - Contem dicionario trilingue curado (PT-BR, EN, ES) cobrindo avisos de VMU/sistema,
    desbloqueio de personagens, dicas dos 10 chefes, todas as esferas da Tikal nas
    12 fases de acao (stg01..stg12), itens/chaves/NPCs dos Adventure Fields e historia.
  - Quando o disco local USA Rev A (En,Ja,Fr,De,Es) estiver presente em
    ~/projects/sa1-zeebo/disc/ (ou SA1_USA_TRACK3), extrai tambem em tempo de build
    todas as tabelas de 5 idiomas das 204 cutscenes (EV*.PRS) e dicas de chefes (B_*.PRS)
    direto para build/zeebo/en.ztx e build/zeebo/es.ztx (sem versionar bytes de ROM).
"""
import ctypes
import glob
import os
import re
import struct
import subprocess
import sys
import tempfile

ZLOC_MAGIC = 0x434F4C5A  # 'ZLOC' LE


def fnv1a_64(data: bytes) -> int:
    h = 0xCBF29CE484222325
    for b in data:
        h ^= b
        h = (h * 0x00000100000001B3) & 0xFFFFFFFFFFFFFFFF
    return h


def parse_text_inc(path: str) -> dict[str, bytes]:
    raw_txt = open(path, encoding="utf-8").read().replace("\\\n", "")
    out = {}
    for m in re.finditer(r'^#define\s+(TEXT_\d+)\s+(.+)$', raw_txt, re.M):
        name, rhs = m.group(1), m.group(2)
        b = bytearray()
        for sm in re.finditer(r'"((?:\\.|[^"])*)"', rhs):
            s = sm.group(1)
            i = 0
            while i < len(s):
                if s[i] == "\\" and i + 1 < len(s):
                    c = s[i + 1]
                    if c == "x":
                        b.append(int(s[i + 2:i + 4], 16))
                        i += 4
                    elif c in "01234567":
                        om = re.match(r"([0-7]{1,3})", s[i + 1:])
                        assert om is not None
                        b.append(int(om.group(1), 8))
                        i += 1 + len(om.group(1))
                    elif c == "n":
                        b.append(10)
                        i += 2
                    elif c == "t":
                        b.append(9)
                        i += 2
                    elif c == "a":
                        b.append(7)
                        i += 2
                    else:
                        b.append(ord(c))
                        i += 2
                else:
                    b.append(ord(s[i]))
                    i += 1
        out[name] = bytes(b)
    return out


# Dicionario trilingue curado: chave JP -> (PT-BR, EN, ES)
CURATED_TRILINGUAL: dict[str, tuple[str, str, str]] = {
    # --- Avisos de Sistema / VMU / Memory Card (advertise) ---
    "テスト": ("Teste", "Test", "Prueba"),
    "警告メッセージのサンプルです": (
        "Exemplo de mensagem de aviso.",
        "This is a sample warning message.",
        "Este es un mensaje de aviso de ejemplo.",
    ),
    "保存に失敗しました。": (
        "Falha ao salvar o jogo.",
        "Failed to save the file.",
        "Error al guardar la partida.",
    ),
    "メモリーカードが": (
        "O cartão de memória não está",
        "The memory card is not",
        "La tarjeta de memoria no está",
    ),
    "正しく差し込まれていません。": (
        "inserido corretamente.",
        "inserted properly.",
        "insertada correctamente.",
    ),
    "メモリーカードの準備ができていません。": (
        "O cartão de memória não está pronto.",
        "The memory card is not ready.",
        "La tarjeta de memoria no está lista.",
    ),
    "このままゲームを開始した場合ファイルを保存": (
        "Se iniciar o jogo assim, não será",
        "If you start the game now, you will",
        "Si inicias el juego ahora, no podrás",
    ),
    "することができません。": (
        "possível salvar o seu progresso.",
        "not be able to save your game.",
        "guardar tu progreso.",
    ),
    "ファイルを保存するためにはコントローラに": (
        "Para salvar o progresso, insira um",
        "To save your game, please insert a",
        "Para guardar la partida, inserta una",
    ),
    "メモリーカードを差し込む必要があります。": (
        "cartão de memória no controle.",
        "memory card into the controller.",
        "tarjeta de memoria en el mando.",
    ),
    "新しいファイルを保存するための空き容量が": (
        "Não há espaço livre suficiente",
        "There is not enough free space",
        "No hay suficiente espacio libre",
    ),
    "ありません。": (
        "para criar um novo arquivo.",
        "to save a new file.",
        "para crear un archivo nuevo.",
    ),
    "このままゲームを開始した場合ファイルを": (
        "Se iniciar o jogo agora, não será",
        "If you start the game now, you will",
        "Si empiezas la partida así, no podrás",
    ),
    "保存することができません。": (
        "possível salvar o arquivo.",
        "not be able to save a file.",
        "guardar el archivo.",
    ),
    "新しいファイルを保存するためには１０の": (
        "São necessários 10 blocos livres",
        "You need 10 free blocks in order",
        "Necesitas 10 bloques libres para",
    ),
    "空きブロックが必要です。": (
        "para salvar um novo arquivo.",
        "to create a new save file.",
        "guardar un archivo nuevo.",
    ),

    # --- Desbloqueio de Personagens Jogaveis (playable.c sprintf) ---
    "ソニック プレイ可能！": (
        "Sonic agora está disponível!",
        "Sonic is now playable!",
        "¡Sonic ya está disponible!",
    ),
    "テイルス プレイ可能！": (
        "Tails agora está disponível!",
        "Tails is now playable!",
        "¡Tails ya está disponible!",
    ),
    "ナックルズ プレイ可能！": (
        "Knuckles agora está disponível!",
        "Knuckles is now playable!",
        "¡Knuckles ya está disponible!",
    ),
    "エミー プレイ可能！": (
        "Amy agora está disponível!",
        "Amy is now playable!",
        "¡Amy ya está disponible!",
    ),
    "Ｅ－１０２ プレイ可能！": (
        "E-102 Gamma agora está disponível!",
        "E-102 Gamma is now playable!",
        "¡E-102 Gamma ya está disponible!",
    ),
    "ビッグ プレイ可能！": (
        "Big agora está disponível!",
        "Big is now playable!",
        "¡Big ya está disponible!",
    ),

    # --- Itens de Nivel / Dica Knuckles ---
    "こっちよ！": ("Por aqui!", "This way!", "¡Por aquí!"),
    "レベルアップルアー！": (
        "Isca de Nível Superior!",
        "Power-Up Lure!",
        "¡Señuelo mejorado!",
    ),
    "これで大物がねらえるよ。": (
        "Agora você pode pescar peixes enormes!",
        "Now you can catch much bigger fish!",
        "¡Ahora podrás pescar peces enormes!",
    ),

    # --- Dicas de Todos os 10 Chefes (b_*) ---
    "ジャンプ中に、もう一度ジャンプボタン\nを押して、ホーミングアタックよ！": (
        "Aperte o botão de pulo outra vez no ar\npara usar o Homing Attack!",
        "Jump up, then press the jump button\nagain to do the Homing Attack!",
        "¡Salta, y vuelve a pulsar el botón de\nsalto para hacer un ataque teledirigido!",
    ),
    "アタマにあるコアを狙って。": (
        "Mire no núcleo na cabeça dele!",
        "Aim for the core inside his head!",
        "¡Apunta al núcleo de su cabeza!",
    ),
    "カオスのスキをついてアタマを\n攻撃するのよ！": (
        "Aproveite a brecha do Chaos e\nataque a cabeça dele!",
        "Wait for an opening and strike\nChaos in the head!",
        "¡Aprovecha cuando Chaos baje la guardia\ny ataca su cabeza!",
    ),
    "コアを攻撃するにはパンチではなく\n滑空や回転アタックを使うのよ": (
        "Para atingir o núcleo, use o planeio\nou o ataque giratório!",
        "Use a glide or spin attack instead\nof punches to hit the core!",
        "¡Usa el planeo o el giro en vez de\nlos puños para golpear el núcleo!",
    ),
    "破裂した小さな水のカタマリはパンチで\n弾き返すことが出来るわ。": (
        "Você pode rebater as pequenas esferas\nde água com seus socos!",
        "You can punch the small water spheres\nright back at him!",
        "¡Puedes devolver las pequeñas bolas\nde agua con tus puñetazos!",
    ),
    "カオスが沼からアタマを出す時が攻撃するチャンスよ！": (
        "Ataque quando o Chaos tirar a cabeça do pântano!",
        "Attack when Chaos pokes his head out of the swamp!",
        "¡Ataca cuando Chaos saque la cabeza del pantano!",
    ),
    "カオスを凍らせることができれば…。\n凍らせる方法を考えて。": (
        "Se ao menos pudéssemos congelar o Chaos...\nPense num jeito de congelá-lo!",
        "If only you could freeze Chaos...\nFind a way to freeze him!",
        "Si pudieras congelar a Chaos...\n¡Piensa en una forma de congelarlo!",
    ),
    "エッグマンの出す衛星をカオスの口の中\nに投げ入れて！": (
        "Jogue as sondas congelantes do Eggman\ndentro da boca do Chaos!",
        "Throw Eggman's freezing probes\ninto Chaos's mouth!",
        "¡Lanza las sondas congelantes de Eggman\ndentro de la boca de Chaos!",
    ),
    "そうすれば、カオスは凍って無防備に\nなる。そのときが攻撃のチャンスよ！": (
        "Assim o Chaos ficará congelado e\ndesprotegido. Hora de atacar!",
        "That will freeze Chaos solid and\ngive you a chance to attack!",
        "¡Así Chaos quedará congelado e indefenso!\n¡Será tu oportunidad de atacar!",
    ),
    "カエルのいるところに向かってルアーを\n投げ入れるのよ": (
        "Lance a isca bem na direção\nonde o Froggy está!",
        "Cast your lure right toward\nwhere Froggy is!",
        "¡Lanza el señuelo justo hacia\ndonde está Froggy!",
    ),
    "カオスが近づいた時がチャンスよ！": (
        "Quando o Chaos chegar perto, é a sua chance!",
        "Your chance is when Chaos comes close!",
        "¡Tu oportunidad es cuando Chaos se acerque!",
    ),
    "カエルのいるところに向かってルアーを\n投げ入れて！": (
        "Lance a isca onde o Froggy está!",
        "Cast your lure right at Froggy!",
        "¡Lanza el señuelo hacia Froggy!",
    ),
    "スピードが最高速になったとき、\nあなたは光の矢になるわ。": (
        "Ao atingir a velocidade máxima,\nvocê se tornará uma flecha de luz!",
        "Reach top speed and you will\nbecome a bolt of light!",
        "¡Al alcanzar la velocidad máxima,\nte convertirás en una flecha de luz!",
    ),
    "その状態でカオスに体当たりよ！": (
        "Atingindo essa velocidade, avance contra o Chaos!",
        "At top speed, charge right into Chaos!",
        "¡A máxima velocidad, embiste contra Chaos!",
    ),
    "後ろにある弱点をねらうのよ": (
        "Mire no ponto fraco nas costas dele!",
        "Aim for the weak spot on his back!",
        "¡Apunta al punto débil de su espalda!",
    ),
    "エッグモービルの本体が弱点よ、近づいたときに攻撃して": (
        "O casco do Eggmóvel é o ponto fraco! Ataque quando ele descer!",
        "The Eggmobile cockpit is his weak spot! Strike when it lands!",
        "¡La cabina del Eggmóvil es el punto débil! ¡Ataca cuando baje!",
    ),
    "まずは足を狙ってバランスを崩すのよ": (
        "Primeiro acerte as pernas para fazê-lo perder o equilíbrio!",
        "Hit its legs first to knock it off balance!",
        "¡Golpea primero las patas para hacerle perder el equilibrio!",
    ),
    "足を攻撃するだけじゃだめ、コクピットを狙うのよ": (
        "Não basta acertar as pernas — mire na cabine do Eggman!",
        "Hitting the legs isn't enough—aim for the cockpit!",
        "¡No basta con golpear las patas, apunta a la cabina!",
    ),
    "エネルギーが集中している向こう側にエッグマンがいるわ": (
        "O Eggman está do outro lado, onde a energia está se concentrando!",
        "Eggman is on the far side where the energy is gathering!",
        "¡Eggman está al otro lado, donde se concentra la energía!",
    ),
    "関節を狙って連続ホーミングアタックよ": (
        "Use Homing Attacks seguidos nos segmentos para atravessar!",
        "Chain Homing Attacks across its joints!",
        "¡Encadena ataques teledirigidos por sus articulaciones!",
    ),
    "そうすればエッグマンのコックピットまで届くはず": (
        "Assim você conseguirá alcançar a cabine do Eggman!",
        "That will carry you right to Eggman's cockpit!",
        "¡Así lograrás llegar hasta la cabina de Eggman!",
    ),
    "回転している針の上に乗ればコックピットまで届きそうよ": (
        "Suba nos discos giratórios com espinhos para alcançar a cabine!",
        "Ride the spinning spike discs across to the cockpit!",
        "¡Sube a los discos giratorios para llegar a la cabina!",
    ),
    "気をつけて、何かたくらんでいるわ": (
        "Cuidado! Ele está tramando um último golpe!",
        "Watch out! He's planning one last trick!",
        "¡Cuidado! ¡Está tramando una última trampa!",
    ),
    "きっとどこかに弱点があるはずよ": (
        "Deve haver um ponto fraco em algum lugar!",
        "There must be a weak spot somewhere!",
        "¡Tiene que haber un punto débil en algún sitio!",
    ),
    "弱点が見つかるまで攻撃を続けて": (
        "Continue atacando até expor o ponto fraco na cabeça!",
        "Keep striking him until his weak spot opens up!",
        "¡Sigue atacándole hasta descubrir su punto débil!",
    ),

    # --- Itens, Chaves e Avisos dos Adventure Fields (adv00..02) ---
    "チャオカード…\nチャオスタジアム会員のしるし": (
        "Cartão Chao...\nComprovante de sócio do Estádio Chao.",
        "Chao Card...\nProof of Chao Stadium membership.",
        "Tarjeta Chao...\nCarnet de socio del Estadio Chao.",
    ),
    "社員カード…\nこれであのビルに入ることができる": (
        "Crachá de Funcionário...\nCom isto posso entrar naquele prédio!",
        "Employee Card...\nNow I can enter that office building!",
        "Tarjeta de empleado...\n¡Con esto puedo entrar en aquel edificio!",
    ),
    "ＩＤ確認": (
        "Identidade confirmada.",
        "ID verified.",
        "Identidad verificada.",
    ),
    "氷の石…どこかのカギみたいだ、\nミスティックルーインで使うのかな": (
        "Pedra de Gelo... Parece uma chave.\nTalvez sirva em Mystic Ruins!",
        "Ice Stone... Looks like a key.\nMaybe I can use it in Mystic Ruins!",
        "Piedra de Hielo... Parece una llave.\n¡Quizá sirva en Mystic Ruins!",
    ),
    "風の石…どこかのカギみたいだ、\n同じ模様を探さなきゃ": (
        "Pedra do Vento... Parece uma chave.\nPreciso achar o pedestal com este símbolo!",
        "Wind Stone... Looks like a key.\nI should look for a matching symbol!",
        "Piedra del Viento... Parece una llave.\n¡Debo buscar un símbolo igual!",
    ),
    "金の石像…どこかのカギみたいだ": (
        "Estátua Dourada... Parece abrir alguma passagem.",
        "Gold Statue... Looks like some kind of key.",
        "Estatua de Oro... Parece una llave.",
    ),
    "銀の石像…どこかのカギみたいだ": (
        "Estátua Prateada... Parece abrir alguma passagem.",
        "Silver Statue... Looks like some kind of key.",
        "Estatua de Plata... Parece una llave.",
    ),
    "鍵が手から離れていく、、、。": (
        "A chave está escapando das suas mãos...",
        "The key is slipping out of your hand...",
        "La llave se escapa de tus manos...",
    ),
    "うまくはまらない。鍵が合わないようだ。": (
        "Não encaixa. Parece ser a chave errada.",
        "It doesn't fit. Must be the wrong key.",
        "No encaja. Parece ser la llave equivocada.",
    ),
    "カートパス…これでトゥインクル\nサーキットに入場できるみたい": (
        "Passe de Kart... Com isto posso\nentrar no Twinkle Circuit!",
        "Kart Pass... With this I can\nenter Twinkle Circuit!",
        "Pase de Kart... ¡Con esto puedo\nentrar en Twinkle Circuit!",
    ),
    "トゥインクルサーキットへようこそ！": (
        "Bem-vindo ao Twinkle Circuit!",
        "Welcome to Twinkle Circuit!",
        "¡Bienvenido a Twinkle Circuit!",
    ),
    "トゥインクルパークへようこそ！": (
        "Bem-vindo ao Twinkle Park!",
        "Welcome to Twinkle Park!",
        "¡Bienvenido a Twinkle Park!",
    ),
    "ただいまカップルサービス実施中": (
        "Promoção especial para casais em vigor!",
        "Couples special promotion now on!",
        "¡Promoción especial para parejas activa!",
    ),
    "イカしたカップル入場無料！": (
        "Casais entram de graça hoje!",
        "Cool couples get in for free!",
        "¡Las parejas entran gratis hoy!",
    ),
    "トゥインクルサーキットがオープン！\nカートパスを持っている方は入場できます": (
        "O Twinkle Circuit está aberto!\nApresente o Passe de Kart para entrar.",
        "Twinkle Circuit is now open!\nKart Pass holders may enter.",
        "¡Twinkle Circuit ya está abierto!\nPresenta el Pase de Kart para entrar.",
    ),
    "トゥインクルパーク\nただいまメンテナンス中": (
        "Twinkle Park:\nEm manutenção no momento.",
        "Twinkle Park:\nClosed for maintenance.",
        "Twinkle Park:\nCerrado por mantenimiento.",
    ),
    "なんだこれ？": (
        "O que é isto?",
        "What's this?",
        "¿Qué es esto?",
    ),
    "自爆スイッチ…コレヲ押シタラ\n自爆シチャウ、と書いてある": (
        "Botão de autodestruição... Diz aqui:\n\"Não aperte ou tudo explode\".",
        "Self-destruct switch... It says:\n\"Push this to blow everything up\".",
        "Botón de autodestrucción... Dice:\n\"Si pulsas esto explotará\".",
    ),
    "スイッチオン！": (
        "Interruptor ativado!",
        "Switch on!",
        "¡Interruptor activado!",
    ),
    "スイッチを押したが何も起こらなかった": (
        "Você apertou o botão, mas nada aconteceu.",
        "You pushed the switch, but nothing happened.",
        "Pulsaste el botón, pero no ocurrió nada.",
    ),
    "カエルくん,\nドコ行っちゃったのかなぁ～？": (
        "Froggy...\nPara onde será que você foi?",
        "Froggy...\nWhere did you go?",
        "Froggy...\n¿Adónde te habrás ido?",
    ),
    "くそっ、エッグマンめ！": (
        "Droga, maldito Eggman!",
        "Darn that Eggman!",
        "¡Maldición, ese Eggman!",
    ),
    "早く 残りのカオスエメラルドを\n探さないと！": (
        "Preciso encontrar logo o resto\ndas Esmeraldas do Caos!",
        "I have to find the rest of\nthe Chaos Emeralds fast!",
        "¡Tengo que encontrar pronto el resto\nde las Chaos Emeralds!",
    ),
    "エッグマンのロボットめ！\n早く エミーを追いかけなきゃ！": (
        "Aquele robô do Eggman levou a Amy!\nPreciso alcançá-los rápido!",
        "Eggman's robot took Amy!\nI have to go after them fast!",
        "¡El robot de Eggman se llevó a Amy!\n¡Debo alcanzarlos rápido!",
    ),
    "あたしたちは だいじょうぶ。\n心配しないで！": (
        "Nós estamos bem.\nNão se preocupe!",
        "We're doing okay.\nDon't worry about us!",
        "Nosotros estamos bien.\n¡No te preocupes!",
    ),
    "ソニック！\nエッグマンは見つかった？": (
        "Sonic!\nVocê encontrou o Eggman?",
        "Sonic!\nDid you find Eggman?",
        "¡Sonic!\n¿Encontraste a Eggman?",
    ),
    "この部屋のどこかに、\n船の変形スイッチがあるはずよ。": (
        "Deve haver um interruptor nesta sala\nque reverte a forma da nave!",
        "Somewhere in this room is the\nswitch that transforms the ship!",
        "¡En algún lugar de esta sala está el\ninterruptor que transforma la nave!",
    ),
    "このスイッチを入れれば\nフロアにリングが出現するはずよ。": (
        "Ative este interruptor para fazer\nanéis aparecerem no salão!",
        "Flip this switch to make rings\nappear on the hall floor!",
        "¡Activa este interruptor para que\naparezcan anillos en la sala!",
    ),
    "近くにスカイデッキ入り口の\nスイッチがあるわ。探してみて。": (
        "O botão de acesso ao Sky Deck está\npor perto. Procure ao redor!",
        "The switch for the Sky Deck entrance\nis nearby. Look around!",
        "El botón de entrada al Sky Deck está\ncerca. ¡Búscalo!",
    ),
    "「スカイデッキ」の入り口を探して！": (
        "Procure a entrada para o Sky Deck!",
        "Find the entrance to Sky Deck!",
        "¡Busca la entrada al Sky Deck!",
    ),
    "「艦長室」に向って！": (
        "Siga para a cabine do capitão!",
        "Head for the Captain's Room!",
        "¡Dirígete al camarote del capitán!",
    ),
    "「スカイデッキ」の入り口を探して。\nマスターエメラルドはそこよ！": (
        "Encontre a entrada do Sky Deck.\nA Esmeralda Mestre está lá!",
        "Find the entrance to Sky Deck.\nThe Master Emerald is there!",
        "Busca la entrada al Sky Deck.\n¡La Master Emerald está allí!",
    ),
    "船の先で大事な友達が戦ってるわ。\n助けてあげて。": (
        "Um grande amigo está lutando na proa\nda nave. Vá ajudá-lo!",
        "A dear friend is fighting at the\nbow of the ship. Go help!",
        "Un gran amigo está luchando en la\nproa de la nave. ¡Ve a ayudarle!",
    ),
    "エッグマンは船の先へ\n逃げていったわ。いそいで！": (
        "O Eggman fugiu para a frente da nave.\nDepressa!",
        "Eggman fled toward the front\nof the ship. Hurry!",
        "Eggman huyó hacia la parte delantera\nde la nave. ¡Date prisa!",
    ),
    "モノレール運行中。スイッチを押して\nモノレールを呼んでください。": (
        "Monotrilho em operação. Aperte o\nbotão para chamar o vagão.",
        "Monorail in service. Press the\nswitch to call the car.",
        "Monorraíl en servicio. Pulsa el\nbotón para llamar al vagón.",
    ),
    "『ホットシェルター』カラ\n外ニ出ルコトガ 可能…": (
        "É possível sair para o exterior\natravés do Hot Shelter...",
        "Exit to the outside is possible\nthrough Hot Shelter...",
        "Es posible salir al exterior\na través de Hot Shelter...",
    ),
    "「ブースター」ね。": (
        "Propulsor a Jato obtido!",
        "That's the Jet Booster!",
        "¡Has obtenido el Propulsor!",
    ),
    "ジャンプボタンを押しつづけると\n少しの間、宙に浮いていられるわ。": (
        "Segure o botão de pulo para planar\nno ar por alguns instantes!",
        "Hold down the jump button to\nhover in midair for a short time!",
        "¡Mantén pulsado el botón de salto\npara flotar unos instantes!",
    ),
    "「参式レーザー銃」よ。": (
        "Canhão Laser Tipo 3 obtido!",
        "That's the Laser Blaster!",
        "¡Has obtenido el Cañón Láser!",
    ),
    "攻撃すると爆発が広がって、\n広範囲の敵を倒すことができるわ。": (
        "Seus disparos causam explosões amplas\ncapazes de atingir vários inimigos!",
        "Your shots create wide blasts that\ncan take out groups of enemies!",
        "¡Tus disparos causan grandes explosiones\nque alcanzan a varios enemigos!",
    ),
    "「戦士の羽」よ。": (
        "Pena de Guerreira obtida!",
        "That's the Warrior Feather!",
        "¡Has obtenido la Pluma de Guerrera!",
    ),
    "回転ハンマー攻撃ができるの。": (
        "Agora você pode usar o Giro de Martelo!",
        "Now you can use the Spin Hammer Attack!",
        "¡Ahora puedes usar el Giro de Martillo!",
    ),
    "アクションボタンを押しながら\n方向キーをぐるぐる回してみて！": (
        "Segure o botão de ação e gire o\ndirecional para rodar o martelo!",
        "Hold the action button and rotate\nthe stick to spin your hammer!",
        "¡Mantén el botón de acción y gira\nla palanca para rotar el martillo!",
    ),
    "「ホットシェルター」を抜ければ\n外へ出られそうよ。がんばって！": (
        "Atravesse o Hot Shelter para sair\nda nave. Boa sorte!",
        "Go through Hot Shelter to get\noutside. Good luck!",
        "¡Atraviesa Hot Shelter para salir\nal exterior! ¡Buena suerte!",
    ),
    "あなたの仲間なら\n「ホットシェルター」にいるわ。": (
        "Seus companheiros estão presos\ndentro do Hot Shelter!",
        "Your friends are being held\ninside Hot Shelter!",
        "¡Tus amigos están encerrados\ndentro de Hot Shelter!",
    ),
    "はやく助け出してあげて。": (
        "Vá resgatá-los depressa!",
        "Hurry and rescue them!",
        "¡Date prisa y rescátalos!",
    ),
    "どうした？\nなに モタモタしてんだ？": (
        "Qual é o problema?\nPor que está demorando tanto?",
        "What's wrong?\nWhy are you dawdling?",
        "¿Qué ocurre?\n¿Por qué tardas tanto?",
    ),
    "はやく エッグキャリアを\n追いかけないと！": (
        "Precisamos perseguir o Egg Carrier\no quanto antes!",
        "We need to chase after the\nEgg Carrier right away!",
        "¡Tenemos que perseguir al\nEgg Carrier cuanto antes!",
    ),
    "緑色に輝く石を\nどっかで 見なかったか？": (
        "Você viu uma pedra brilhando em\nverde por algum lugar?",
        "Have you seen a glowing green\nstone anywhere around here?",
        "¿Has visto una piedra verde\nbrillante por alguna parte?",
    ),
    "ごめん、ボクが\nちゃんと 持っていれば…": (
        "Desculpe... Se eu tivesse segurado\na Esmeralda direito...",
        "Sorry... If only I had held\nonto the Emerald tighter...",
        "Lo siento... Si hubiera sujetado\nmejor la Esmeralda...",
    ),
    "\t石像が2つ、\n\t過去へのトビラ…": (
        "Duas estátuas de pedra...\nO portal para o passado...",
        "Two stone statues...\nThe doorway to the past...",
        "Dos estatuas de piedra...\nLa puerta hacia el pasado...",
    ),
    "\tトロッコが動くみたいね\n\tジャングルへ続いているらしいわ": (
        "O vagão de mina está funcionando!\nEle leva direto para a selva.",
        "The mine cart looks working!\nIt seems to lead into the jungle.",
        "¡La vagoneta funciona!\nParece llevar directo a la jungla.",
    ),
    "\tこの近くに\n\tテイルスの工房があるはずよ": (
        "A oficina do Tails fica\nbem aqui perto!",
        "Tails' workshop should be\nsomewhere right near here!",
        "¡El taller de Tails está\nmuy cerca de aquí!",
    ),
    "\tステーションスクエアへ行けば\n\t何かみつかるはず": (
        "Se for para Station Square,\nvocê deve encontrar alguma pista!",
        "Head to Station Square and\nyou might find a clue!",
        "¡Si vas a Station Square,\nseguro encontrarás alguna pista!",
    ),
    "\t氷の模様をした石を\n\tどこかでみかけなかった？": (
        "Você não viu uma pedra com símbolo\nde gelo em algum lugar?",
        "Did you spot a stone with\nan ice pattern anywhere?",
        "¿No has visto una piedra con\nun símbolo de hielo en algún sitio?",
    ),

    # --- Esferas de Dica da Tikal nas 12 Fases de Acao (stg01..stg12) ---
    "ジャンプ中にもう一度": (
        "Aperte o botão de pulo",
        "While jumping, press",
        "Mientras saltas, pulsa",
    ),
    "ジャンプボタンを押して。": (
        "outra vez no ar!",
        "the jump button again!",
        "¡el botón de salto otra vez!",
    ),
    "ホーミングアタックよ。": (
        "Isso faz o Homing Attack!",
        "That does the Homing Attack!",
        "¡Harás un ataque teledirigido!",
    ),
    "この１番パネルの上でジャンプすれば\n\t２番、３番のパネルまで行けるはずよ。": (
        "Pule sobre o painel nº 1 para ser\nlançado em sequência até o 2 e o 3!",
        "Jump on panel #1 to chain your\nway across panels #2 and #3!",
        "¡Salta en el panel nº 1 para llegar\nencadenando hasta el 2 y el 3!",
    ),
    "１番以外はすぐにジャンプしないと\n\t落ちてしまうから気をつけて。": (
        "Nos painéis após o nº 1, pule logo\nao tocar neles para não cair!",
        "Jump right as you land on panels\npast #1, or you will fall!",
        "¡Tras el nº 1 debes saltar enseguida\nal tocarlos o te caerás!",
    ),
    "ジャンプ中にもう一度ジャンプボタン！\n\tそれで簡単に敵を倒せるはずよ。": (
        "Aperte pulo novamente no ar!\nAssim você derrota inimigos facilmente!",
        "Press jump again in midair!\nYou can defeat enemies easily!",
        "¡Pulsa salto otra vez en el aire!\n¡Así derrotarás enemigos fácilmente!",
    ),
    "あなたの探しているカエルは\n\tこの先にいるわよ。": (
        "O sapo que você está procurando\nestá mais adiante!",
        "The frog you are looking for\nis just up ahead!",
        "¡La rana que estás buscando\nestá más adelante!",
    ),
    "どこかに隠れた通路があるばす。\n\t探してみて。": (
        "Há uma passagem secreta escondida\npor perto. Procure bem!",
        "There is a hidden passage nearby.\nLook around for it!",
        "¡Hay un pasadizo secreto cerca!\n¡Búscalo bien!",
    ),
    "どこかに隠れた通路があるばす。": (
        "Deve haver uma passagem secreta aqui.",
        "There must be a hidden passage here.",
        "Debe de haber un pasaje secreto aquí.",
    ),
    "探してみて。": (
        "Procure ao redor!",
        "Try looking around!",
        "¡Intenta buscarlo!",
    ),
    "あなたの探しているロボットは\n\tこの先よ。": (
        "O robô que você procura\nestá logo à frente!",
        "The robot you are looking for\nis right up ahead!",
        "¡El robot que buscas\nestá más adelante!",
    ),
    "風の力で、見えない道ができるはず。\n\t勇気を出してゲートをくぐってみて。": (
        "A força do vento cria um caminho no ar.\nTenha coragem e atravesse o portal!",
        "The wind forms an unseen path.\nBe brave and step through the gate!",
        "¡El viento crea un camino invisible!\n¡Ten valor y cruza el portal!",
    ),
    "上にあがっていけば、\n\t竜巻の外へ出られるはずよ。": (
        "Continue subindo pelos destroços\npara escapar do tornado!",
        "Keep climbing upward to break\nout of the tornado!",
        "¡Sigue subiendo para salir\ndel interior del tornado!",
    ),
    "ダッシュリングをくぐれば、少しの間\n\t加速することができるわよ。": (
        "Atravesse os anéis de impulso para\nganhar velocidade no ar!",
        "Fly through dash rings for a\nburst of speed in midair!",
        "¡Cruza los anillos impulsores para\nacelerar en el aire!",
    ),
    "空を飛べばショートカットできる\n\t場所があるはず。探してみて。": (
        "Voando alto você pode encontrar\nbons atalhos. Experimente!",
        "Fly high to find great shortcuts\nthrough the stage!",
        "¡Si vuelas alto encontrarás buenos\natajos! ¡Pruébalo!",
    ),
    "落ちないように、気をつけてね。": (
        "Tome cuidado para não cair!",
        "Be careful not to fall!",
        "¡Ten cuidado de no caerte!",
    ),
    "落ちないように気をつけてね！": (
        "Cuidado para não cair lá embaixo!",
        "Watch your step so you don't fall!",
        "¡Cuidado con caerte ahí abajo!",
    ),
    "困ったときは私を探してみて": (
        "Se tiver dúvidas, procure por mim!",
        "Look for me whenever you need a hint!",
        "¡Búscame cuando necesites ayuda!",
    ),
    "困った時は私を探してみて。": (
        "Quando precisar de ajuda, fale comigo!",
        "Touch me whenever you need help!",
        "¡Acércate a mí si necesitas ayuda!",
    ),
    "タルをぶつければ、ロボットを少しだけ": (
        "Jogue barris no perseguidor para",
        "Throw barrels at the robot to",
        "Lanza barriles al robot para",
    ),
    "足止めすることができるわ。": (
        "atrasá-lo por alguns instantes!",
        "slow him down for a moment!",
        "¡frenarlo por unos instantes!",
    ),
    "あの風船につかまれば\n\tここから脱出できるわよ。": (
        "Segure naquele balão para\nescapar daqui!",
        "Grab onto that balloon to\nescape from here!",
        "¡Agárrate a ese globo para\nescapar de aquí!",
    ),
    "あなたを追ってきたロボットが\n\t近くまで来ているはずよ。": (
        "O robô que está perseguindo você\njá está muito perto!",
        "The robot chasing after you\nis getting very close!",
        "¡El robot que te persigue\nya está muy cerca!",
    ),
    "あのロボットにつかまったら終わり。\n\t何としても逃げきって。": (
        "Não deixe aquele robô agarrar você!\nFuja a todo custo!",
        "Don't let that robot catch you!\nGet away at all costs!",
        "¡Si ese robot te atrapa se acabó!\n¡Huye como sea!",
    ),
    "敵にロックオンされても、逃げまわれば": (
        "Mesmo na mira do inimigo, continue",
        "Even when locked on, keep moving",
        "Aunque te apunten, sigue",
    ),
    "大丈夫。がんばって。": (
        "se movendo sem parar!",
        "around to dodge! Hang in there!",
        "¡moviéndote sin parar! ¡Ánimo!",
    ),
    "敵にロックオンされても、逃げまわれば\n\t大丈夫。がんばって。": (
        "Mesmo na mira do inimigo, continue\nse movendo sem parar!",
        "Even when targeted, keep moving\nto dodge! Hang in there!",
        "¡Aunque te fijen en la mira, sigue\nmoviéndote sin parar!",
    ),
    "池には、カエル以外に": (
        "Além do Froggy, há muitos peixes",
        "Besides Froggy, there are lots of",
        "Además de Froggy, hay muchos",
    ),
    "たくさんの魚がいるわよ。": (
        "diferentes neste lago!",
        "different fish in this pool!",
        "¡peces distintos en este estanque!",
    ),
    "敵を倒せば、\n\tカートに乗ることができるのよ": (
        "Derrote o inimigo para assumir\no volante do kart!",
        "Defeat the enemy to hop into\nthe kart and drive!",
        "¡Derrota al enemigo para subirte\nal kart y conducir!",
    ),
    "三つのボタンを全部押せば、\n\t奥にあるドアが開くはずよ": (
        "Pise nos três botões para abrir\no portão ao fundo!",
        "Press all three buttons to open\nthe door in the back!",
        "¡Pulsa los tres botones para abrir\nla puerta del fondo!",
    ),
    "リングをとればとるほど、": (
        "Quanto mais anéis você pegar,",
        "The more rings you collect,",
        "Cuantos más anillos recojas,",
    ),
    "カートのスピードは速くなるわ": (
        "mais rápido o seu kart corre!",
        "the faster your kart runs!",
        "¡más rápido correrá tu kart!",
    ),
    "ドラム缶に入ると、\n\tロボットに気づかれないみたいね": (
        "Escondida dentro de um tambor,\no robô não consegue ver você!",
        "Hide inside a steel drum so the\nrobot won't spot you!",
        "¡Si te escondes en un bidón,\nel robot no te verá!",
    ),
    "カート操作方法": (
        "Controles do Kart:",
        "Kart Controls:",
        "Controles del Kart:",
    ),
    "アクセル：ジャンプボタン\n\tブレーキ：アクションボタン": (
        "Acelerar: Botão de Pulo\nFrear: Botão de Ação",
        "Accelerate: Jump Button\nBrake: Action Button",
        "Acelerar: Botón de Salto\nFrenar: Botón de Acción",
    ),
    "ヘリコプターにつかまれば、\n\tこの先に進めるはずよ。": (
        "Agarre-se no helicóptero para\natravessar para o outro lado!",
        "Grab onto the helicopter to\ncross over to the next area!",
        "¡Agárrate al helicóptero para\ncruzar al otro lado!",
    ),
    "でも、プロペラは危険だから気をつけて。": (
        "Mas cuidado com as hélices lá em cima!",
        "Watch out for the spinning blades!",
        "¡Pero ten cuidado con las hélices!",
    ),
    "ヘリコプターのプロペラに気をつけて": (
        "Cuidado com as hélices do helicóptero!",
        "Watch out for the helicopter blades!",
        "¡Cuidado con las hélices del helicóptero!",
    ),
    "車は危ないから気をつけてね": (
        "Cuidado com os carros na avenida!",
        "Watch out for oncoming cars!",
        "¡Ten cuidado con los coches!",
    ),
    "地上には敵がたくさんいるわ\n\tできるだけ上の道を進んで": (
        "Há muitos inimigos nas ruas lá embaixo.\nTente seguir pelo alto!",
        "There are lots of enemies down below.\nTry taking the high road!",
        "¡Abajo hay muchos enemigos!\n¡Intenta avanzar por arriba!",
    ),
    "ビルの上にあるタンクは\n\tパンチで壊すことができるわ": (
        "Os tanques no topo dos prédios\npodem ser quebrados no soco!",
        "You can smash the water tanks\non the rooftops with punches!",
        "¡Puedes romper los tanques de las\nazoteas a puñetazos!",
    ),
    "パンチで壊せるものの中に\n\tエメラルドが隠されてることもあるの": (
        "Fragmentos de Esmeralda podem estar\nescondidos dentro de objetos quebráveis!",
        "Emerald pieces can be hidden\ninside breakable objects!",
        "¡Puede haber fragmentos de Esmeralda\ndentro de objetos rompibles!",
    ),
    "レーダーが激しく反応する場所に\n\tエメラルドのかけらがあるはずよ": (
        "Onde o radar apitar mais rápido,\nhá um fragmento de Esmeralda!",
        "Where the radar beeps fastest,\nan Emerald piece is close!",
        "¡Donde el radar pite más rápido\nhabrá un fragmento de Esmeralda!",
    ),
    "レーダーが激しく反応する場所に\n\tエメラルドの欠片があるはずよ": (
        "Onde o radar apitar mais rápido,\nhá um fragmento de Esmeralda!",
        "Where the radar beeps fastest,\nan Emerald piece is close!",
        "¡Donde el radar pite más rápido\nhabrá un fragmento de Esmeralda!",
    ),
    "敵の体内にエメラルドが隠れている\n\tこともあるわよ": (
        "Às vezes um fragmento de Esmeralda\nestá dentro de um inimigo!",
        "Sometimes an Emerald piece is\nhidden inside an enemy!",
        "¡A veces hay un fragmento de\nEsmeralda dentro de un enemigo!",
    ),
    "エメラルドは、土の中に\n\t埋まっていることもあるわ。": (
        "Alguns fragmentos de Esmeralda\nestão enterrados no chão!",
        "Some Emerald pieces are buried\nunderground!",
        "¡Algunos fragmentos de Esmeralda\nestán enterrados bajo tierra!",
    ),
    "あやしい場所は掘って調べてみて。": (
        "Cave nos pontos suspeitos para procurar!",
        "Try digging in suspicious spots!",
        "¡Excava en los lugares sospechosos!",
    ),
    "このロケットは縦に打ち出されるわ。\n\t最後の着地地点に気をつけて。": (
        "Este foguete sobe na vertical.\nPreste atenção onde vai pousar!",
        "This rocket launches straight up.\nWatch where you land!",
        "¡Este cohete sube en vertical!\n¡Fíjate bien dónde aterrizas!",
    ),
    "ダイナマイトを壊せば\n\t先に進めるわよ": (
        "Destrua as dinamites para abrir\no caminho à frente!",
        "Destroy the dynamite packs to\nopen the path ahead!",
        "¡Destruye la dinamita para abrir\nel camino hacia delante!",
    ),
    "こっちは反対よ。もどって！": (
        "Sentido errado! Volte para trás!",
        "Wrong way! Turn back!",
        "¡Dirección contraria! ¡Vuelve!",
    ),
    "L.Rボタンで\n\tカメラをまわすことができるわよ": (
        "Use os botões L e R para\ngirar a câmera!",
        "Use the L and R buttons to\nrotate the camera!",
        "¡Usa los botones L y R para\ngirar la cámara!",
    ),
    "敵を倒しながら、先に進むのよ。": (
        "Derrote os inimigos para avançar!",
        "Defeat the enemies as you push ahead!",
        "¡Derrota a los enemigos para avanzar!",
    ),
    "上昇する溶岩に気をつけて。": (
        "Cuidado com a lava subindo!",
        "Watch out for the rising lava!",
        "¡Cuidado con la lava que sube!",
    ),
    "ロケットには、スイッチを押さないと\n\t出てこないものもあるみたい。": (
        "Alguns foguetes só aparecem depois\nque você aciona um interruptor.",
        "Some rockets only appear after\nyou press a nearby switch.",
        "Algunos cohetes solo aparecen tras\npulsar un interruptor.",
    ),
    "風が強くなると、吹き飛ばされちゃう。": (
        "Quando a ventania apertar, cuidado para não voar longe!",
        "Strong gusts of wind can blow you away!",
        "¡Cuando arrecie el viento, cuidado con salir volando!",
    ),
    "船がスピードを上げる時は、\nどこかつかまる場所を探して。": (
        "Quando a nave acelerar, segure-se\nem alguma barra!",
        "When the ship speeds up, grab\nonto a rail and hold tight!",
        "¡Cuando la nave acelere, agárrate\na alguna barandilla!",
    ),
    "砲身の中身が弱点よ。": (
        "O interior do canhão principal é o ponto fraco!",
        "Inside the cannon barrel is the weak spot!",
        "¡El interior del cañón es su punto débil!",
    ),
    "砲身が水平になった時をねらって\nロケットを撃ち込んで！": (
        "Espere o canhão nivelar e dispare\num míssil lá dentro!",
        "Wait for the barrel to level out\nand fire straight inside!",
        "¡Espera a que el cañón se nivele\ny dispara dentro!",
    ),
    "この制御レバーを押すか引くかすれば\n船の傾きをコントロールできるはずよ。": (
        "Empurre ou puxe esta alavanca para\ncontrolar a inclinação do Egg Carrier!",
        "Push or pull this control lever\nto tilt the Egg Carrier!",
        "¡Empuja o tira de esta palanca para\ninclinar el Egg Carrier!",
    ),
    "「警告！！」": ("ALERTA!", "WARNING!", "¡ALERTA!"),
    "落下物に注意。": (
        "Cuidado com queda de objetos!",
        "Watch out for falling objects!",
        "¡Cuidado con los objetos que caen!",
    ),
    "この奥にある鏡を操作すれば\n\t進むべき道がみつかるはずよ。": (
        "Alinhe os espelhos mais à frente\npara iluminar o caminho na escuridão!",
        "Aim the mirrors up ahead to\nlight your path through the dark!",
        "¡Orienta los espejos más adelante\npara iluminar el camino!",
    ),
    "部屋に隠された３つのスイッチを押せば\n\t正面のトビラがひらくはずよ。": (
        "Acione os 3 interruptores escondidos\nna sala para abrir a porta central!",
        "Press all 3 switches hidden in\nthe room to open the front door!",
        "¡Pulsa los 3 interruptores ocultos\npara abrir la puerta central!",
    ),
    "このスイッチを押せば\n\t水の高さが変化するわ。": (
        "Aperte este interruptor para mudar\no nível da água!",
        "Press this switch to raise\nthe water level!",
        "¡Pulsa este interruptor para cambiar\nel nivel del agua!",
    ),
    "このスイッチで壁のパネルを光らせて。\n\t光ったパネルは歩くことができるのよ。": (
        "Acenda os painéis na parede em ordem;\nvocê pode correr pelos painéis acesos!",
        "Light up the wall panels in order;\nyou can run across lit panels!",
        "¡Ilumina los paneles en orden;\npodrás correr sobre los encendidos!",
    ),
    "ツララにつかまってジャンプすれば\n\t背中の方向に飛び移ることができるわ。": (
        "Segure nas estalactites de gelo e pule\npara saltar para trás!",
        "Grab onto an icicle and jump\nto leap backward!",
        "¡Agárrate a los carámbanos y salta\npara impulsarte hacia atrás!",
    ),
    "ただし、長い間つかまっていると\n\tすべって落ちてしまうから気をつけて！": (
        "Mas não segure por muito tempo ou\nvocê vai escorregar!",
        "Don't hang on too long or you\nwill slip right off!",
        "¡Pero no aguantes demasiado tiempo\no te resbalarás!",
    ),
    "凍らされても、何度かジャンプすれば\n\t脱出できるはずよ。": (
        "Se ficar congelado, aperte pulo\nvárias vezes para quebrar o gelo!",
        "If frozen solid, tap jump\nrepeatedly to break free!",
        "¡Si te congelan, pulsa salto varias\nveces para romper el hielo!",
    ),
    "ジャンプ台でタイミングよく\n\tジャンプボタンを放すの。": (
        "Solte o botão de pulo na ponta\nda rampa no tempo certo!",
        "Release the jump button right\nat the lip of the ramp!",
        "¡Suelta el botón de salto justo\nen el borde de la rampa!",
    ),
    "岩を使えば氷を割ることができるわよ。": (
        "Use as rochas para quebrar o gelo!",
        "Use boulders to smash through the ice!",
        "¡Usa las rocas para romper el hielo!",
    ),
    "ここは金庫よ。スイッチに乗れば、\n\tリングを預けられるわよ。": (
        "Este é o cofre! Suba no botão\npara depositar seus anéis.",
        "This is the vault! Step on the\nswitch to deposit your rings.",
        "¡Esta es la cámara acorazada! Pisa el\nbotón para depositar tus anillos.",
    ),
    "リングをたくさん預ければ、\n\tきっと道がひらけるはずよ。": (
        "Acumule bastante anéis no cofre\npara alcançar a Esmeralda no alto!",
        "Deposit lots of rings in the vault\nto reach the prize up high!",
        "¡Acumula muchos anillos en la cámara\npara abrir el camino hacia arriba!",
    ),
    "この先の転送装置を使えば\n\tピンボールコースへ行けるわよ。": (
        "Entre no teletransportador à frente\npara jogar nas mesas de Pinball!",
        "Step into the teleporter ahead\nto play the Pinball tables!",
        "¡Entra en el teletransportador para\njugar en las mesas de Pinball!",
    ),
    "ＬＲボタンで左右のフリッパーを\n\t操作する事ができます。": (
        "Use os botões L e R para controlar\nos flippers esquerdo e direito!",
        "Use the L and R buttons to\nflip the left and right flippers!",
        "¡Usa los botones L y R para mover\nlos flippers izquierdo y derecho!",
    ),
    "スイッチでエレベータが降りてきます。": (
        "O botão faz o elevador descer.",
        "The switch brings the elevator down.",
        "El botón hace bajar el ascensor.",
    ),
    "降りてくるまで、どこかへ隠れて。": (
        "Esconda-se até o elevador chegar!",
        "Hide somewhere until it arrives!",
        "¡Escóndete hasta que llegue!",
    ),
    "この扉の中のどれかが正解よ。": (
        "Uma destas portas é a saída certa!",
        "One of these doors is the right exit!",
        "¡Una de estas puertas es la correcta!",
    ),
    "急いで正解のトビラをみつけて。": (
        "Encontre a porta certa depressa!",
        "Hurry and find the right door!",
        "¡Date prisa y encuentra la puerta!",
    ),
    "この中に隠れて、ゆっくり逃げるのよ。\n\tジャンプすれば外に出れるわ！": (
        "Esconda-se aí dentro e avance devagar.\nPule quando quiser sair!",
        "Hide inside and sneak away.\nJump whenever you want to hop out!",
        "¡Escóndete dentro y avanza despacio!\n¡Salta para salir!",
    ),
    "走りながらハンマーをつかえば\n\tこの先も飛びこえられるはずよ": (
        "Use o martelo em corrida para dar\num grande salto adiante!",
        "Swing your hammer while running\nto vault high into the air!",
        "¡Usa el martillo en carrera para\ndar un gran salto!",
    ),
    "台の上では、バランスをとらないと\n落ちてしまうわよ。": (
        "Mantenha o equilíbrio sobre a plataforma\npara não cair!",
        "Keep your balance on the platform\nso you don't fall off!",
        "¡Mantén el equilibrio sobre la\nplataforma para no caerte!",
    ),
    "このハンドルをまわせば\nリフトが動くようね。": (
        "Gire esta válvula para mover o elevador!",
        "Turn this wheel to move the lift!",
        "¡Gira esta rueda para mover el elevador!",
    ),
    "ハンドルをつかんで、方向キーを\n左にまわせばトビラが開くようね。": (
        "Segure a manivela e gire para a esquerda\npara abrir a comporta!",
        "Grab the handle and turn left\nto open the floodgate!",
        "¡Sujeta la manivela y gira a la\nizquierda para abrir la compuerta!",
    ),
    "「左１、右３」って書いてあるわ。": (
        "Está escrito: \"1 para a esquerda, 3 para a direita\".",
        "It says: \"1 to the left, 3 to the right\".",
        "Dice: \"1 a la izquierda, 3 a la derecha\".",
    ),

    # --- Cenas Principais da Historia (ev0001, ev0002, ev0045, etc.) ---
    "Great! ごきげんだね！": (
        "Demais! Agora a coisa ficou animada!",
        "Ah, Yeah! This is happenin'!",
        "¡Ah, sí! ¡Justo como lo imaginaba!",
    ),
    "なんだ？": (
        "O que foi isso?!",
        "What's up?",
        "¿Qué pasa?",
    ),
    "ハン！ 逃げるのか？": (
        "Hah! Já vai fugir?",
        "Huh! Running away already?",
        "¡Ja! ¿Ya vas a huir?",
    ),
    "やっと 見つけたぞ。\n": (
        "Finalmente encontrei você!\n",
        "At last I've found you!\n",
        "¡Por fin te he encontrado!\n",
    ),
    "ほーっほっほっほっほ！": (
        "Ho-ho-ho-ho-ho!",
        "Ho-ho-ho-ho-ho!",
        "¡Jo, jo, jo, jo, jo!",
    ),
    "「行うもの。其は 七つの混沌」": (
        "\"Os servidores são os sete Caos...\"",
        "\"The servers are the seven Chaos...\"",
        "\"Los servidores son los siete Caos...\"",
    ),
    "あら、こんにちわ。\n": (
        "Oh, olá!\n",
        "Oh, hello there!\n",
        "¡Oh, hola!\n",
    ),
    "あの…今のは…？": (
        "Ei... o que você acabou de recitar?",
        "Um... what was that rhyme?",
        "Oye... ¿qué acabas de decir?",
    ),
    "ああ…": ("Ah...", "Oh...", "Ah..."),
    "おばあちゃんが教えてくれた言葉よ。\n": (
        "São palavras que minha avó me ensinou.\n",
        "Those are words my grandmother taught me.\n",
        "Son palabras que me enseñó mi abuela.\n",
    ),
    "絶対 忘れちゃいけないって。\n": (
        "Ela disse para eu jamais esquecê-las.\n",
        "She told me never to forget them.\n",
        "Me dijo que jamás las olvidara.\n",
    ),
    "あのエメラルドの数と同じ…": (
        "Sete... O mesmo número das Esmeraldas do Caos!",
        "Seven... Just like the Chaos Emeralds!",
        "Siete... ¡El mismo número de las Chaos Emeralds!",
    ),
    "エメラルド…": (
        "As Esmeraldas...",
        "Emeralds?",
        "¿Emeralds?",
    ),
    "あなた、初めて お会いするわね。": (
        "Acho que nunca nos vimos por aqui antes.",
        "I don't think I've met you before.",
        "Creo que no nos habíamos visto antes.",
    ),
    "お名前は なんて言うの？\n": (
        "Qual é o seu nome?\n",
        "What is your name?\n",
        "¿Cómo te llamas?\n",
    ),
}


def extract_usa_disc_en_es(repo_root: str) -> tuple[dict[int, str], dict[int, str]]:
    """Extrai opcionalmente tabelas de 5 idiomas (JA/EN/FR/ES/DE) do disco USA Rev A local."""
    if "SA1_USA_TRACK3" in os.environ:
        env_p = os.environ["SA1_USA_TRACK3"]
        track3 = env_p if (env_p and os.path.isfile(env_p)) else ""
    else:
        def_p = os.path.expanduser(
            "~/projects/sa1-zeebo/disc/Sonic Adventure (USA) (En,Ja,Fr,De,Es) (Rev A)/"
            "Sonic Adventure (USA) (En,Ja,Fr,De,Es) (Rev A) (Track 3).bin"
        )
        track3 = def_p if os.path.isfile(def_p) else ""
    if not track3:
        return {}, {}

    prs_c = os.path.join(repo_root, "ports", "zeebo", "assets", "prs.c")
    prs_inc = os.path.join(repo_root, "ports", "zeebo", "assets")
    if not os.path.isfile(prs_c):
        return {}, {}

    en_by_hash: dict[int, str] = {}
    es_by_hash: dict[int, str] = {}

    with tempfile.TemporaryDirectory() as td:
        so_path = os.path.join(td, "libprs_host.so")
        try:
            subprocess.run(
                ["gcc", "-O2", "-shared", "-fPIC", prs_c, f"-I{prs_inc}", "-o", so_path],
                check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
            )
            libprs = ctypes.CDLL(so_path)
            libprs.prs_decompressed_size.argtypes = [ctypes.c_char_p, ctypes.c_int]
            libprs.prs_decompressed_size.restype = ctypes.c_int
            libprs.prs_unpack.argtypes = [ctypes.c_char_p, ctypes.c_int, ctypes.c_char_p, ctypes.c_int]
            libprs.prs_unpack.restype = ctypes.c_int
        except Exception:
            return {}, {}

        def read_sec(fh, lba: int) -> bytes:
            fh.seek((lba - 45000) * 2352 + 16)
            return fh.read(2048)

        def read_iso_file(fh, lba: int, sz: int) -> bytes:
            out = bytearray()
            rem, cur = sz, lba
            while rem > 0:
                fh.seek((cur - 45000) * 2352 + 16)
                ch = fh.read(min(2048, rem))
                out.extend(ch)
                rem -= len(ch)
                cur += 1
            return bytes(out)

        def list_dir(fh, lba: int, sz: int) -> dict[str, tuple[int, int]]:
            entries = {}
            for s in range((sz + 2047) // 2048):
                blk = read_sec(fh, lba + s)
                pos = 0
                while pos < 2048 and blk[pos] != 0:
                    rlen = blk[pos]
                    rec = blk[pos:pos + rlen]
                    flba = struct.unpack_from("<I", rec, 2)[0]
                    fsz = struct.unpack_from("<I", rec, 10)[0]
                    nlen = rec[32]
                    name = rec[33:33 + nlen].decode("ascii", errors="ignore").split(";")[0]
                    entries[name.upper()] = (flba, fsz)
                    pos += rlen
            return entries

        def clean_sub(raw_s: bytes) -> str:
            b = raw_s[1:] if raw_s[:1] in (b"\t", b"\a") else raw_s
            return b.replace(b"\n\x07", b"\n").replace(b"\x07", b"").decode("cp1252", errors="replace").strip("\x00")

        def scan_blob(blob: bytes, bases: tuple[int, ...]):
            sz = len(blob)
            nd = sz // 4
            if nd < 8:
                return
            dwords = struct.unpack_from(f"<{nd}I", blob, 0)
            # Padrao 1: cabecalho de 5 tabelas [t_ja, t_en, t_fr, t_es, t_de]
            for i in range(nd - 4):
                t0 = dwords[i]
                if t0 < 0x0C800000:
                    continue
                d1 = dwords[i + 1] - t0
                if d1 < 4 or d1 > 2048 or (d1 & 3) != 0:
                    continue
                if (dwords[i + 2] - dwords[i + 1] != d1 or
                        dwords[i + 3] - dwords[i + 2] != d1 or
                        dwords[i + 4] - dwords[i + 3] != d1):
                    continue
                cnt = d1 // 4
                for base in bases:
                    if base <= t0 and (dwords[i + 4] + d1 - base) <= sz:
                        o0 = (t0 - base) // 4
                        if o0 + 5 * cnt > nd:
                            continue
                        if not all(dwords[o0 + k] == 0 or (base <= dwords[o0 + k] < base + sz) for k in range(5 * cnt)):
                            continue
                        for idx in range(cnt):
                            p_ja = dwords[o0 + idx]
                            p_en = dwords[o0 + cnt + idx]
                            p_es = dwords[o0 + 3 * cnt + idx]
                            if p_ja == 0:
                                continue
                            s_ja = blob[p_ja - base: blob.find(b"\x00", p_ja - base)]
                            b_ja = s_ja[1:] if s_ja[:1] in (b"\t", b"\a") else s_ja
                            if not b_ja or not any(c >= 0x80 for c in b_ja):
                                continue
                            h = fnv1a_64(b_ja)
                            if p_en:
                                s_en = clean_sub(blob[p_en - base: blob.find(b"\x00", p_en - base)])
                                if 0 < len(s_en.encode("utf-8")) < 500:
                                    en_by_hash[h] = s_en
                            if p_es:
                                s_es = clean_sub(blob[p_es - base: blob.find(b"\x00", p_es - base)])
                                if 0 < len(s_es.encode("utf-8")) < 500:
                                    es_by_hash[h] = s_es
                        break

            # Padrao 2: quintuplas de structs de dica {ptr, dur, voice, 0} x 5 idiomas (B_*.PRS)
            for i in range(nd - 20):
                dur = dwords[i + 1]
                if not (30 <= dur <= 1200) or dwords[i + 3] != 0:
                    continue
                if not all(dwords[i + 4 * L + 1] == dur and dwords[i + 4 * L + 2] == dwords[i + 2] and dwords[i + 4 * L + 3] == 0 for L in range(1, 5)):
                    continue
                ptrs = [dwords[i + 4 * L] for L in range(5)]
                for base in bases:
                    if all(base <= p < base + sz for p in ptrs):
                        s_ja = blob[ptrs[0] - base: blob.find(b"\x00", ptrs[0] - base)]
                        b_ja = s_ja[1:] if s_ja[:1] in (b"\t", b"\a") else s_ja
                        if b_ja and any(c >= 0x80 for c in b_ja):
                            h = fnv1a_64(b_ja)
                            s_en = clean_sub(blob[ptrs[1] - base: blob.find(b"\x00", ptrs[1] - base)])
                            s_es = clean_sub(blob[ptrs[3] - base: blob.find(b"\x00", ptrs[3] - base)])
                            if 0 < len(s_en.encode("utf-8")) < 500:
                                en_by_hash[h] = s_en
                            if 0 < len(s_es.encode("utf-8")) < 500:
                                es_by_hash[h] = s_es
                        break

        with open(track3, "rb") as fh:
            pvd = read_sec(fh, 45016)
            if pvd[1:6] != b"CD001":
                return {}, {}
            root_lba, root_sz = struct.unpack_from("<I", pvd, 158)[0], struct.unpack_from("<I", pvd, 166)[0]
            root = list_dir(fh, root_lba, root_sz)
            if "1ST_READ.BIN" in root:
                scan_blob(read_iso_file(fh, *root["1ST_READ.BIN"]), (0x8C010000,))
            if "SONICADV" in root:
                sa_dir = list_dir(fh, *root["SONICADV"])
                for fn, (flba, fsz) in sorted(sa_dir.items()):
                    if not fn.endswith(".PRS"):
                        continue
                    low = fn[:-4].lower()
                    if not low.startswith(("ev", "b_", "stg", "adv", "al_", "advertise", "summary", "minicart", "shooting", "sboard", "tikal")):
                        continue
                    raw = read_iso_file(fh, flba, fsz)
                    cap = libprs.prs_decompressed_size(raw, len(raw))
                    if cap <= 0 or cap > 6 * 1024 * 1024:
                        continue
                    dst = ctypes.create_string_buffer(cap)
                    if libprs.prs_unpack(raw, len(raw), dst, cap) == cap:
                        scan_blob(dst.raw[:cap], (0x0C900000, 0x8C900000, 0x0CB00000, 0x0CB80000))

    return en_by_hash, es_by_hash


def collect_all_languages(repo_root: str) -> tuple[dict[int, bytes], dict[int, bytes], dict[int, bytes]]:
    gen_root = os.path.join(repo_root, "build", "gen")
    pt_map: dict[int, bytes] = {}
    en_map: dict[int, bytes] = {}
    es_map: dict[int, bytes] = {}

    # 0. Se o disco USA Rev A local existir, carrega base oficial EN/ES para cutscenes/chefes
    usa_en, usa_es = extract_usa_disc_en_es(repo_root)
    for h, s in usa_en.items():
        en_map[h] = s.encode("utf-8")
    for h, s in usa_es.items():
        es_map[h] = s.encode("utf-8")

    def register_raw_sjis(target: dict[int, bytes], sjis_bytes: bytes, text_utf8: str):
        if not sjis_bytes:
            return
        body = sjis_bytes[1:] if sjis_bytes[0] in (9, 7) else sjis_bytes
        if not body:
            return
        enc = text_utf8.encode("utf-8")
        if 0 < len(enc) < 500:
            target[fnv1a_64(body)] = enc

    # 1. Registra as 6 mensagens dinamicas de playable.c ("\t<nome> プレイ可能！")
    play_inc = os.path.join(gen_root, "src", "progress", "playable", "text.inc")
    if os.path.exists(play_inc):
        pd = parse_text_inc(play_inc)
        suffix = pd.get("TEXT_7", b"")
        unlock_keys = {
            "TEXT_1": "ソニック プレイ可能！",
            "TEXT_2": "テイルス プレイ可能！",
            "TEXT_3": "ナックルズ プレイ可能！",
            "TEXT_4": "エミー プレイ可能！",
            "TEXT_5": "Ｅ－１０２ プレイ可能！",
            "TEXT_6": "ビッグ プレイ可能！",
        }
        for tk, jp_k in unlock_keys.items():
            if tk in pd and suffix and jp_k in CURATED_TRILINGUAL:
                pt_s, en_s, es_s = CURATED_TRILINGUAL[jp_k]
                raw_full = pd[tk] + b" " + suffix
                register_raw_sjis(pt_map, raw_full, pt_s)
                register_raw_sjis(en_map, raw_full, en_s)
                register_raw_sjis(es_map, raw_full, es_s)

    # 2. Varre todos os text.inc e aplica o dicionario trilingue curado
    skip_dirs = ("src/save/card/", "modules/al_main/card/", "modules/advertise/voice_save/")
    for p in sorted(glob.glob(os.path.join(gen_root, "**", "text.inc"), recursive=True)):
        rel = os.path.relpath(p, gen_root).replace("\\", "/")
        if any(rel.startswith(sd) for sd in skip_dirs) or "textures" in rel:
            continue
        defs = parse_text_inc(p)
        for _, raw_b in defs.items():
            if not any(b >= 0x80 for b in raw_b):
                continue
            body_b = raw_b[1:] if raw_b[0] in (9, 7) else raw_b
            try:
                jp_str = body_b.decode("cp932")
            except UnicodeDecodeError:
                continue
            jp_clean = jp_str.strip(" ")
            tup = (CURATED_TRILINGUAL.get(jp_str) or
                   CURATED_TRILINGUAL.get(jp_str.rstrip("\n")) or
                   CURATED_TRILINGUAL.get(jp_clean))
            if tup is not None:
                for dst_m, txt in ((pt_map, tup[0]), (en_map, tup[1]), (es_map, tup[2])):
                    if jp_str.endswith("\n") and not txt.endswith("\n"):
                        txt = txt + "\n"
                    txt = txt.replace("\n\t", "\n")
                    register_raw_sjis(dst_m, body_b, txt)

    return pt_map, en_map, es_map


def write_zloc(dst_path: str, entries: dict[int, bytes]) -> tuple[int, int]:
    sorted_items = sorted(entries.items(), key=lambda kv: kv[0])
    cnt = len(sorted_items)
    pool_base = 8 + cnt * 12
    idx_buf = bytearray(8 + cnt * 12)
    struct.pack_into("<II", idx_buf, 0, ZLOC_MAGIC, cnt)
    pool = bytearray()

    for i, (h64, utf8_b) in enumerate(sorted_items):
        off = pool_base + len(pool)
        ln = len(utf8_b)
        assert off < (1 << 22) and ln < 1024
        h_lo = h64 & 0xFFFFFFFF
        h_hi = (h64 >> 32) & 0xFFFFFFFF
        off_len = off | (ln << 22)
        struct.pack_into("<III", idx_buf, 8 + i * 12, h_lo, h_hi, off_len)
        pool.extend(utf8_b)
        pool.append(0)

    os.makedirs(os.path.dirname(os.path.abspath(dst_path)), exist_ok=True)
    with open(dst_path, "wb") as fh:
        fh.write(idx_buf)
        fh.write(pool)
    return cnt, len(idx_buf) + len(pool)


def main():
    repo = sys.argv[1] if len(sys.argv) > 1 else "."
    arg2 = sys.argv[2] if len(sys.argv) > 2 else os.path.join(repo, "build", "zeebo")
    out_dir = os.path.dirname(arg2) if arg2.endswith(".ztx") else arg2

    pt_map, en_map, es_map = collect_all_languages(repo)
    for fname, mp in (("ptbr.ztx", pt_map), ("en.ztx", en_map), ("es.ztx", es_map)):
        dst = os.path.join(out_dir, fname)
        cnt, sz = write_zloc(dst, mp)
        print(f"gen_loc: {fname:9s} -> {cnt:4d} entradas ({sz:6d} B) em {dst}")


if __name__ == "__main__":
    main()
