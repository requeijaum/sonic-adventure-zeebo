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
import json
import os
import re
import struct
import subprocess
import sys
import tempfile
import textwrap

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
        "Aproveite a brecha do Caos e\nataque a cabeça dele!",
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
        "Ataque quando o Caos tirar a cabeça do pântano!",
        "Attack when Chaos pokes his head out of the swamp!",
        "¡Ataca cuando Chaos saque la cabeza del pantano!",
    ),
    "カオスを凍らせることができれば…。\n凍らせる方法を考えて。": (
        "Se ao menos pudéssemos congelar o Caos...\nPense num jeito de congelá-lo!",
        "If only you could freeze Chaos...\nFind a way to freeze him!",
        "Si pudieras congelar a Chaos...\n¡Piensa en una forma de congelarlo!",
    ),
    "エッグマンの出す衛星をカオスの口の中\nに投げ入れて！": (
        "Jogue as sondas congelantes do Eggman\ndentro da boca do Caos!",
        "Throw Eggman's freezing probes\ninto Chaos's mouth!",
        "¡Lanza las sondas congelantes de Eggman\ndentro de la boca de Chaos!",
    ),
    "そうすれば、カオスは凍って無防備に\nなる。そのときが攻撃のチャンスよ！": (
        "Assim o Caos ficará congelado e\ndesprotegido. Hora de atacar!",
        "That will freeze Chaos solid and\ngive you a chance to attack!",
        "¡Así Chaos quedará congelado e indefenso!\n¡Será tu oportunidad de atacar!",
    ),
    "カエルのいるところに向かってルアーを\n投げ入れるのよ": (
        "Lance a isca bem na direção\nonde o Froggy está!",
        "Cast your lure right toward\nwhere Froggy is!",
        "¡Lanza el señuelo justo hacia\ndonde está Froggy!",
    ),
    "カオスが近づいた時がチャンスよ！": (
        "Quando o Caos chegar perto, é a sua chance!",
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
        "Atingindo essa velocidade, avance contra o Caos!",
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
        "Pedra de Gelo... Parece uma chave.\nTalvez sirva nas Ruínas Místicas!",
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
        "Passe de Kart... Com isto posso\nentrar na Pisca-Pista!",
        "Kart Pass... With this I can\nenter Twinkle Circuit!",
        "Pase de Kart... ¡Con esto puedo\nentrar en Twinkle Circuit!",
    ),
    "トゥインクルサーキットへようこそ！": (
        "Bem-vindo à Pisca-Pista!",
        "Welcome to Twinkle Circuit!",
        "¡Bienvenido a Twinkle Circuit!",
    ),
    "トゥインクルパークへようこそ！": (
        "Bem-vindo ao Pisca-Parque!",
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
        "A Pisca-Pista está aberta!\nApresente o Passe de Kart para entrar.",
        "Twinkle Circuit is now open!\nKart Pass holders may enter.",
        "¡Twinkle Circuit ya está abierto!\nPresenta el Pase de Kart para entrar.",
    ),
    "トゥインクルパーク\nただいまメンテナンス中": (
        "Pisca-Parque:\nEm manutenção no momento.",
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
        "O botão de acesso ao Convés Aéreo está\npor perto. Procure ao redor!",
        "The switch for the Sky Deck entrance\nis nearby. Look around!",
        "El botón de entrada al Sky Deck está\ncerca. ¡Búscalo!",
    ),
    "「スカイデッキ」の入り口を探して！": (
        "Procure a entrada para o Convés Aéreo!",
        "Find the entrance to Sky Deck!",
        "¡Busca la entrada al Sky Deck!",
    ),
    "「艦長室」に向って！": (
        "Siga para a cabine do capitão!",
        "Head for the Captain's Room!",
        "¡Dirígete al camarote del capitán!",
    ),
    "「スカイデッキ」の入り口を探して。\nマスターエメラルドはそこよ！": (
        "Encontre a entrada do Convés Aéreo.\nA Esmeralda Mestre está lá!",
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
        "É possível sair para o exterior\natravés do Abrigo Ardente...",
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
        "Atravesse o Abrigo Ardente para sair\nda nave. Boa sorte!",
        "Go through Hot Shelter to get\noutside. Good luck!",
        "¡Atraviesa Hot Shelter para salir\nal exterior! ¡Buena suerte!",
    ),
    "あなたの仲間なら\n「ホットシェルター」にいるわ。": (
        "Seus companheiros estão presos\ndentro do Abrigo Ardente!",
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
        "Precisamos perseguir o Egg Cargueiro\no quanto antes!",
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
        "Se for para a Capital Terminal,\nvocê deve encontrar alguma pista!",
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
        "Empurre ou puxe esta alavanca para\ncontrolar a inclinação do Egg Cargueiro!",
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


CP1252_TO_LATIN1 = str.maketrans({
    "\u2018": "'", "\u2019": "'", "\u201a": ",",
    "\u201c": '"', "\u201d": '"', "\u201e": '"',
    "\u2026": "...", "\u2013": "-", "\u2014": "-",
    "\u0152": "OE", "\u0153": "oe", "\u0160": "S", "\u0161": "s",
    "\u0178": "Y", "\u017d": "Z", "\u017e": "z", "\u02c6": "^", "\u02dc": "~",
    "\u2122": "TM", "\u2022": "-", "\u20ac": "EUR",
})

SUMMARY_REUSED_HEADERS: dict[str, tuple[str, str, str]] = {
    "TEXT_10":  ("\tEu sou o Sonic!", "\tI'm Sonic!", "\t¡Soy Sonic!"),
    "TEXT_11":  ("\tSonic the Hedgehog!", "\tSonic the Hedgehog!", "\t¡Sonic the Hedgehog!"),
    "TEXT_161": ("\tMeu nome é Miles \"Tails\" Prower,", "\tMy name is Miles \"Tails\" Prower,", "\tMe llamo Miles \"Tails\" Prower,"),
    "TEXT_162": ("\tmas podem me chamar de Tails!", "\tbut everyone calls me Tails!", "\t¡pero todos me llaman Tails!"),
    "TEXT_182": ("\tEu sou o Tails!", "\tI'm Tails!", "\t¡Soy Tails!"),
    "TEXT_187": ("\tvamos ver!", "\tlet's see!", "\t¡veamos!"),
    "TEXT_255": ("\tEu sou Knuckles the Echidna.", "\tI'm Knuckles the Echidna.", "\tSoy Knuckles the Echidna."),
    "TEXT_256": ("\tPodem me chamar de Knuckles.", "\tYou can call me Knuckles.", "\tPuedes llamarme Knuckles."),
    "TEXT_335": ("\tEu sou a Amy Rose! Uma garota", "\tI'm Amy Rose! A cheerful", "\t¡Soy Amy Rose! ¡Una chica"),
    "TEXT_346": ("\talegre e cheia de energia!", "\tand energetic girl!", "\talegre y llena de energía!"),
    "TEXT_390": ("\tE-102. Codinome: \"Gamma\".", "\tE-102. Code name: \"Gamma\".", "\tE-102. Nombre clave: \"Gamma\"."),
    "TEXT_391": ("\tFoi esse o nome que o homem me deu.", "\tThat was the name the man gave me.", "\tÉse fue el nombre que me dio aquel hombre."),
    "TEXT_392": ("\tO nome dele é Dr. Eggman.", "\tHis name is Dr. Eggman.", "\tSu nombre es Dr. Robotnik."),
    "TEXT_399": ("\tEu sou E-102, codinome \"Gamma\",", "\tI am E-102, code name \"Gamma\",", "\tSoy E-102, nombre clave \"Gamma\","),
    "TEXT_400": ("\tum robô criado pelo", "\ta robot created by", "\tun robot creado por el"),
    "TEXT_401": ("\tDr. Eggman.", "\tDr. Eggman.", "\tDr. Robotnik."),
    "TEXT_412": ("\t\"Vá até a cela e pegue o pássaro da garota.\"", "\t\"Go to the cell and take the bird.\"", "\t\"Ve a la celda y quítale el pájaro.\""),
    "TEXT_413": ("\tEssa foi a minha próxima ordem.", "\tThat was my next order.", "\tÉsa fue mi siguiente orden."),
    "TEXT_414": ("\tMissão aceita. Iniciando operação.", "\tMission acknowledged. Moving out.", "\tMisión aceptada. Iniciando operación."),
    "TEXT_430": ("\tEu sou E-102 \"Gamma\".", "\tI am E-102 \"Gamma\".", "\tSoy E-102 \"Gamma\"."),
    "TEXT_437": ("\tPor decisão própria, destruirei os robôs", "\tBy my own will, I must destroy Eggman's", "\tPor decisión propia, destruiré los robots"),
    "TEXT_438": ("\tde Eggman e libertarei os animais", "\tmachines and rescue the animals", "\tde Robotnik y rescataré a los animales"),
    "TEXT_439": ("\tque lhes servem de energia.", "\ttrapped inside them.", "\tatrapados en su interior."),
    "TEXT_450": ("\tHuum... Eu sou o Big, o gato.", "\tMmm... I'm Big the Cat.", "\tMmm... Soy Big el Gato."),
}


def sanitize_latin1(raw_b: bytes) -> str:
    b = raw_b[1:] if raw_b[:1] in (b"\t", b"\a") else raw_b
    b = b.replace(b"\r\n", b"\n").replace(b"\n\x07", b"\n").replace(b"\n\t", b"\n").replace(b"\x07", b"")
    s = b.decode("cp1252", errors="ignore").translate(CP1252_TO_LATIN1)
    out = "".join(ch for ch in s if ch == "\n" or 0x20 <= ord(ch) <= 0x7E or 0xA0 <= ord(ch) <= 0xFF)
    return out.strip("\x00")


def valid_latin_str(s: str) -> bool:
    if not s or len(s.encode("utf-8")) >= 500:
        return False
    ascii_ok = sum(1 for ch in s if ch == "\n" or 0x20 <= ord(ch) <= 0x7E)
    if ascii_ok < len(s) * 0.72:
        return False
    return any(ch.isalpha() for ch in s) or (len(s) <= 12 and all(ch in "0123456789 !?.,'-()\n" for ch in s))


def _norm_jp_bytes(b: bytes) -> bytes:
    body = b[1:] if b[:1] in (b"\t", b"\a") else b
    return body.replace(b"\n\x07", b"\n").replace(b"\n\t", b"\n").replace(b"\x07", b"")


def _count_script_branches(blob: bytes, base: int, p_script: int) -> int:
    if p_script == 0:
        return 1
    off = p_script - base
    if off < 0 or off >= len(blob):
        return 0
    branches = 1
    while off + 2 <= len(blob):
        w = struct.unpack_from("<h", blob, off)[0]
        off += 2
        if w == -1:
            return branches
        if w == -2:
            branches += 1
        elif w in (-3, -4, -5):
            off += 2
        elif w in (-6, -7):
            while off + 2 <= len(blob) and struct.unpack_from("<h", blob, off)[0] >= 0:
                off += 2
        else:
            return 0
    return 0


def _parse_field_messages(blob: bytes) -> list[list[list[bytes]]]:
    if len(blob) < 16:
        return []
    people, tbl_ptr = struct.unpack_from("<II", blob, 0)
    base = 0x0CB48000
    for b_cand in (0x0CB46000, 0x0CB48000, 0x0CB4A000):
        toff = tbl_ptr - b_cand
        if 8 <= toff <= len(blob) - 8:
            p0 = struct.unpack_from("<I", blob, toff)[0]
            if p0 == 0 or (b_cand <= p0 < b_cand + len(blob)):
                base = b_cand
                break
    toff = tbl_ptr - base
    if toff < 8 or toff >= len(blob):
        return []
    rows = []
    pos = toff
    while pos + 8 <= len(blob):
        p_scr, p_runs = struct.unpack_from("<II", blob, pos)
        ok_scr = (p_scr == 0) or (base <= p_scr < base + len(blob))
        ok_run = (p_runs == 0) or (base <= p_runs < base + len(blob))
        if not (ok_scr and ok_run) or (p_scr == 0 and p_runs == 0 and len(rows) >= people):
            break
        nb = _count_script_branches(blob, base, p_scr) if p_runs != 0 else 0
        branch_runs = []
        if p_runs != 0 and nb > 0:
            roff = p_runs - base
            for _ in range(nb):
                lines = []
                while roff + 4 <= len(blob):
                    ps = struct.unpack_from("<I", blob, roff)[0]
                    roff += 4
                    if ps == 0:
                        break
                    if base <= ps < base + len(blob):
                        end = blob.find(b"\x00", ps - base)
                        lines.append(blob[ps - base:end])
                    else:
                        break
                branch_runs.append(lines)
        rows.append(branch_runs)
        pos += 8
    return rows


def _align_balloon_run(bj_list: list[bytes], bw_list: list[bytes]) -> list[tuple[bytes, bytes]]:
    n, m = len(bj_list), len(bw_list)
    if n == 0 or m == 0:
        return []
    clean_w = [x[1:] if x[:1] in (b"\t", b"\a") else x for x in bw_list]
    if n == m:
        return [(bj_list[i], clean_w[i]) for i in range(n)]
    if m > n:
        return [(bj_list[i], b"\n".join(clean_w[(i * m) // n:((i + 1) * m) // n])) for i in range(n)]
    all_lines = [ln for item in clean_w for ln in item.split(b"\n") if ln.strip()]
    if len(all_lines) >= n:
        L = len(all_lines)
        return [(bj_list[i], b"\n".join(all_lines[(i * L) // n:((i + 1) * L) // n])) for i in range(n)]
    padded = all_lines + [b"..."] * (n - len(all_lines))
    return [(bj_list[i], padded[i]) for i in range(n)]


def _ascii_fold(s: str) -> str:
    """Reduz o texto ao repertorio do compositor 24x24: ASCII + Latin-1.

    O renderizador so tem glifos para 0x20..0x7E e 0xA0..0xFF. Aspas curvas,
    travessoes, reticencias e afins viram equivalente ASCII; o que nao tiver
    equivalente e descartado.
    """
    rep = {
        "\u2014": "-", "\u2013": "-", "\u2012": "-", "\u2015": "-", "\u2212": "-",
        "\u2018": "'", "\u2019": "'", "\u201a": ",", "\u201b": "'",
        "\u201c": '"', "\u201d": '"', "\u201e": '"', "\u201f": '"',
        "\u2026": "...", "\u2022": "-", "\u00b7": "-", "\u2032": "'", "\u2033": '"',
        "\u00a0": " ", "\u200b": "", "\u200c": "", "\u200d": "", "\ufeff": "",
        "\u2192": "->", "\u2190": "<-", "\u21b5": "\n", "\u00ad": "",
    }
    out = []
    for ch in s:
        o = ord(ch)
        if ch in ("\n", "\t", "\x07") or 0x20 <= o <= 0x7E or 0xA0 <= o <= 0xFF:
            out.append(ch)
        elif ch in rep:
            out.append(rep[ch])
        else:
            out.append("")
    return "".join(out)


def _reflow_pt_summary(repo_root: str, gen_root: str, pt_map: dict[int, bytes]) -> int:
    """Redistribui o PT-BR de cada pagina do SUMMARY nos slots de linha do JP.

    O corpus PT foi traduzido com o paragrafo inteiro na mao: o conteudo de uma
    pagina esta completo, mas fatiado em tamanhos diferentes dos slots do japones
    (o alfabeto latino ocupa mais linhas). Sem este passo cada slot recebe o
    pedaco errado e o resumo aparece deslocado, com frases cortadas no meio.
    Junta o texto dos slots de uma pagina, refaz o wrap para exatamente n_slots
    linhas e devolve o marcador \\a quando o original tinha.
    """
    sum_c = os.path.join(repo_root, "modules", "summary", "summary.c")
    inc_p = os.path.join(gen_root, "modules", "summary", "summary", "text.inc")
    if not (os.path.isfile(sum_c) and os.path.isfile(inc_p)):
        return 0
    try:
        src = open(sum_c, encoding="utf-8").read()
    except OSError:
        return 0
    defs = parse_text_inc(inc_p)
    pages_fixed = 0
    for cn in ("sonic", "tails", "knuckles", "amy", "e102", "big", "supersonic"):
        m_lines = re.search(rf"char \*{cn}_summary_lines\[\d+\] = \{{([^}}]+)\}};", src, re.S)
        m_pgs = re.search(rf"struct summary_page {cn}_summary_pages\[\d+\] = \{{(.*?)\n\}};", src, re.S)
        if not (m_lines and m_pgs):
            continue
        toks = re.findall(r'(TEXT_\d+|"")', m_lines.group(1))
        for cnt_s, idx_s in re.findall(r"\{[0-9.]+F,\s*(\d+),\s*&" + cn + r"_summary_lines\[(\d+)\]\}", m_pgs.group(1)):
            cnt = int(cnt_s)
            start = int(idx_s)
            hashes: list[int] = []
            texts: list[str] = []
            bell = False
            for t in toks[start:start + cnt]:
                raw = defs.get(t)
                if not raw:
                    continue
                if b"\x07" in raw:
                    bell = True
                body = raw[1:] if raw[:1] in (9, 7) else raw
                h = fnv1a_64(body)
                enc = pt_map.get(h)
                if not enc:
                    continue
                hashes.append(h)
                texts.append(enc.decode("utf-8").strip().lstrip("\t"))
            if len(texts) < 2:
                continue
            joined = re.sub(r"\s+", " ", " ".join(t for t in texts if t)).strip()
            if not joined:
                continue
            fitted = _fit_summary_lines([joined], cnt)
            for h, s in zip(hashes, fitted):
                pt_map[h] = s.encode("utf-8")
            if bell and hashes:
                last = hashes[-1]
                cur = pt_map[last].decode("utf-8")
                if "\x07" not in cur:
                    pt_map[last] = (cur.replace("\x07", "") + "\x07").encode("utf-8")
            pages_fixed += 1
    return pages_fixed


def _wrap_to_slots(text: str, n: int, maxw: int = 44) -> list[str]:
    """Quebra o texto em no maximo n linhas, sem perder conteudo.

    A caixa de dialogo do SA1 tem largura fixa e o japones ja vem quebrado em
    linhas curtas. Se a traducao latina nao couber no mesmo numero de slots, o
    texto sai da caixa: reflui para caber.
    """
    t = re.sub(r"\s+", " ", text).strip()
    if n <= 0 or not t:
        return []
    for w in range(20, maxw + 1):
        wr = textwrap.wrap(t, width=w, break_long_words=False, break_on_hyphens=False)
        if len(wr) <= n:
            return wr + [""] * (n - len(wr))
    wr = textwrap.wrap(t, width=maxw, break_long_words=False, break_on_hyphens=False)
    return wr[:n - 1] + [" ".join(wr[n - 1:])]


def _reflow_by_width(m: dict[int, bytes], maxw: int = 44, hard: int = 48) -> int:
    """Quebra por largura as entradas que estouram a caixa (sem depender do JP).

    Vale para os bancos de NPC (`*_mes_*.bin`), que nao passam por `text.inc`:
    o texto latino ocupa mais espaco que o japones e uma linha de 90 chars sai
    da caixa de dialogo. Cresce o numero de linhas ate caber, com teto de 3.
    """
    fixed = 0
    for h, enc in list(m.items()):
        cur = enc.decode("utf-8")
        if cur.startswith("\t"):
            continue  # summary tem passo proprio
        ctrl = "\x07" if "\x07" in cur else ""
        body = cur.replace("\x07", "")
        trailing_nl = body.endswith("\n")
        body = body.rstrip("\n")
        if not body.strip():
            continue
        lines = body.split("\n")
        if all(len(l) <= hard for l in lines):
            continue
        need = min(3, max(len(lines), (len(body) + maxw - 1) // maxw))
        fitted = _wrap_to_slots(body, need, maxw)
        if not fitted:
            continue
        new = "\n".join(fitted) + ("\n" if trailing_nl else "") + ctrl
        if new != cur:
            m[h] = new.encode("utf-8")
            fixed += 1
    return fixed


def _reflow_one(raw_b: bytes, cur: str) -> str:
    """Reflui UM dialogo para os slots de linha do original japones.

    So mexe quando o JP tem '\\n' (a caixa quebra ali) ou quando a traducao
    passou da largura segura. Preserva TAB/\\a de controle e quebra final.
    """
    if cur.startswith("\t"):
        return cur  # summary tem passo proprio
    try:
        jp = raw_b.decode("cp932")
    except UnicodeDecodeError:
        return cur
    ctrl = "\x07" if "\x07" in cur else ""
    body = cur.replace("\x07", "")
    trailing_nl = body.endswith("\n")
    body = body.rstrip("\n")
    jp_lines = [x for x in jp.replace("\x07", "").split("\n") if x.strip()]
    n_slots = len(jp_lines) if len(jp_lines) >= 2 else (2 if len(body) > 52 else 1)
    lines = [l for l in body.split("\n") if l.strip()]
    if not (len(lines) < n_slots or any(len(l) > 45 for l in lines)):
        return cur
    fitted = _wrap_to_slots(body, n_slots)
    if not fitted:
        return cur
    return "\n".join(fitted) + ("\n" if trailing_nl else "") + ctrl


def _fit_summary_lines(src_lines: list[str], n_slots: int) -> list[str]:
    if n_slots <= 0:
        return []
    clean = [ln.strip() for ln in src_lines if ln.strip()]
    if not clean:
        return ["\t..."] * n_slots
    if len(clean) == n_slots and all(len(x) <= 46 for x in clean):
        return ["\t" + ln for ln in clean]
    text = re.sub(r"\s+", " ", " ".join(clean)).strip()
    words = text.split(" ")
    if n_slots == 1:
        return ["\t" + text[:52].rstrip()]
    best = None
    for width in range(16, 50):
        wrapped = textwrap.wrap(text, width=width, break_long_words=False, break_on_hyphens=False)
        if len(wrapped) == n_slots and all(len(x) <= 48 for x in wrapped):
            best = wrapped
            break
    if best is None:
        for width in range(24, 52):
            wrapped = textwrap.wrap(text, width=width, break_long_words=False, break_on_hyphens=False)
            if len(wrapped) <= n_slots:
                best = wrapped
                break
    if best is None:
        wrapped = textwrap.wrap(text, width=46, break_long_words=False, break_on_hyphens=False)
        lines_out = wrapped[:n_slots - 1] + [" ".join(wrapped[n_slots - 1:])]
    else:
        lines_out = list(best)
    # Se sobrou menos linhas que slots, divide a maior linha ao meio para nao deixar slot em branco
    while len(lines_out) < n_slots:
        li = max(range(len(lines_out)), key=lambda idx: len(lines_out[idx].split()))
        ws = lines_out[li].split()
        if len(ws) >= 2:
            mid = len(ws) // 2
            lines_out = lines_out[:li] + [" ".join(ws[:mid]), " ".join(ws[mid:])] + lines_out[li + 1:]
        else:
            lines_out.append("...")
    return ["\t" + ln for ln in lines_out]


def extract_usa_disc_en_es(
    repo_root: str,
) -> tuple[dict[int, str], dict[int, str], dict[bytes, str], dict[bytes, str]]:
    """Extrai opcionalmente todas as strings oficiais EN/ES do disco USA Rev A local."""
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
        return {}, {}, {}, {}

    prs_c = os.path.join(repo_root, "ports", "zeebo", "assets", "prs.c")
    prs_inc = os.path.join(repo_root, "ports", "zeebo", "assets")
    if not os.path.isfile(prs_c):
        return {}, {}, {}, {}

    en_by_hash: dict[int, str] = {}
    es_by_hash: dict[int, str] = {}
    en_by_norm: dict[bytes, str] = {}
    es_by_norm: dict[bytes, str] = {}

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
            return {}, {}, {}, {}

        def unpack_prs(raw: bytes) -> bytes:
            cap = libprs.prs_decompressed_size(raw, len(raw))
            if cap <= 0 or cap > 6 * 1024 * 1024:
                return b""
            dst = ctypes.create_string_buffer(cap)
            return dst.raw[:cap] if libprs.prs_unpack(raw, len(raw), dst, cap) == cap else b""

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

        def ok_ja(raw_s: bytes) -> bool:
            if not raw_s or len(raw_s) > 480:
                return False
            b = raw_s[1:] if raw_s[:1] in (b"\t", b"\a") else raw_s
            if not b or any((c < 0x20 and c not in (7, 9, 10, 13)) or c == 0x7F for c in b):
                return False
            try:
                b.decode("cp932")
                return any(c >= 0x80 for c in b)
            except UnicodeDecodeError:
                return False

        def record_pair(sj: bytes, se_s: str, ss_s: str):
            b_ja = sj[1:] if sj[:1] in (b"\t", b"\a") else sj
            h = fnv1a_64(b_ja)
            nk = _norm_jp_bytes(sj)
            en_by_hash[h] = se_s
            es_by_hash[h] = ss_s
            en_by_norm[nk] = se_s
            es_by_norm[nk] = ss_s

        def scan_blob(blob: bytes, extra_bases: tuple[int, ...] = ()):
            sz = len(blob)
            nd = sz // 4
            if nd < 8:
                return
            dwords = struct.unpack_from(f"<{nd}I", blob, 0)
            bases = list(dict.fromkeys(list(extra_bases) + [
                0x0C900000, 0x0C920000, 0x8C900000, 0x8C920000,
                0x0CA70000, 0x0CB00000, 0x0CB80000, 0x8C010000, 0x0C710000,
            ]))

            # Padrao 1: cabecalho de 5 tabelas [t_ja, t_en, t_fr, t_es, t_de]
            for i in range(nd - 4):
                t0 = dwords[i]
                if (t0 & 0x7F000000) != 0x0C000000:
                    continue
                d1 = dwords[i + 1] - t0
                if d1 < 4 or d1 > 4096 or (d1 & 3) != 0:
                    continue
                if dwords[i + 2] - dwords[i + 1] != d1 or dwords[i + 3] - dwords[i + 2] != d1:
                    continue
                if abs((dwords[i + 4] - dwords[i + 3]) - d1) > 8:
                    continue
                cnt = d1 // 4
                for base in bases:
                    if base <= t0 and (dwords[i + 3] + d1 - base) <= sz:
                        o0 = (t0 - base) // 4
                        if o0 + 4 * cnt > nd:
                            continue
                        if not all(dwords[o0 + k] == 0 or (base <= dwords[o0 + k] < base + sz) for k in range(4 * cnt)):
                            continue
                        pairs = []
                        for idx in range(cnt):
                            p_ja, p_en, p_es = dwords[o0 + idx], dwords[o0 + cnt + idx], dwords[o0 + 3 * cnt + idx]
                            if p_ja == 0 or p_en == 0:
                                continue
                            s_ja = blob[p_ja - base:blob.find(b"\x00", p_ja - base)]
                            s_en = sanitize_latin1(blob[p_en - base:blob.find(b"\x00", p_en - base)])
                            s_es = sanitize_latin1(blob[p_es - base:blob.find(b"\x00", p_es - base)]) if p_es else s_en
                            if ok_ja(s_ja) and valid_latin_str(s_en):
                                pairs.append((s_ja, s_en, s_es if valid_latin_str(s_es) else s_en))
                        if pairs:
                            for s_ja, s_en, s_es in pairs:
                                record_pair(s_ja, s_en, s_es)
                            break

            # Padrao 2: quintuplas de structs de dica {ptr, dur, voice, 0} x 5 idiomas (B_*.PRS)
            for i in range(nd - 20):
                dur = dwords[i + 1]
                if not (15 <= dur <= 1800) or dwords[i + 3] != 0:
                    continue
                if not all(dwords[i + 4 * L + 1] == dur and dwords[i + 4 * L + 3] == 0 for L in range(1, 5)):
                    continue
                ptrs = [dwords[i + 4 * L] for L in range(5)]
                for base in bases:
                    if all(base <= p < base + sz for p in ptrs):
                        s_ja = blob[ptrs[0] - base:blob.find(b"\x00", ptrs[0] - base)]
                        s_en = sanitize_latin1(blob[ptrs[1] - base:blob.find(b"\x00", ptrs[1] - base)])
                        s_es = sanitize_latin1(blob[ptrs[3] - base:blob.find(b"\x00", ptrs[3] - base)])
                        if ok_ja(s_ja) and valid_latin_str(s_en):
                            record_pair(s_ja, s_en, s_es if valid_latin_str(s_es) else s_en)
                        break

            # Padrao 3: 5 tabelas paralelas de struct script_row {script, runs} (STG* / ADV0100 / ADV0130)
            for i in range(nd - 4):
                t0 = dwords[i]
                if (t0 & 0x7F000000) != 0x0C000000:
                    continue
                d1 = dwords[i + 1] - t0
                if d1 < 8 or d1 > 4096 or (d1 & 7) != 0:
                    continue
                if dwords[i + 2] - dwords[i + 1] != d1 or dwords[i + 3] - dwords[i + 2] != d1:
                    continue
                nrows = d1 // 8
                for base in bases:
                    if base <= t0 and (dwords[i + 3] + d1 - base) <= sz:
                        o0 = (t0 - base) // 4
                        if o0 + 8 * nrows > nd:
                            continue

                        def rd_n_page_runs(p_run: int, nb: int) -> list[list[bytes]]:
                            runs_out = []
                            po = p_run - base
                            for _ in range(nb):
                                cur_r = []
                                while po + 8 <= sz:
                                    pt, _st = struct.unpack_from("<II", blob, po)
                                    po += 8
                                    if pt == 0:
                                        break
                                    if base <= pt < base + sz:
                                        cur_r.append(blob[pt - base:blob.find(b"\x00", pt - base)])
                                    else:
                                        return []
                                runs_out.append(cur_r)
                            return runs_out

                        got_any = False
                        for r_idx in range(nrows):
                            p_scr_ja, p_run_ja = dwords[o0 + 2 * r_idx], dwords[o0 + 2 * r_idx + 1]
                            p_run_en = dwords[o0 + 2 * (nrows + r_idx) + 1]
                            p_run_es = dwords[o0 + 2 * (3 * nrows + r_idx) + 1]
                            if p_run_ja == 0 or p_run_en == 0 or not (base <= p_run_ja < base + sz and base <= p_run_en < base + sz):
                                continue
                            nb = _count_script_branches(blob, base, p_scr_ja)
                            if nb <= 0:
                                continue
                            rj_runs = rd_n_page_runs(p_run_ja, nb)
                            re_runs = rd_n_page_runs(p_run_en, nb)
                            rs_runs = rd_n_page_runs(p_run_es, nb) if (base <= p_run_es < base + sz) else re_runs
                            for bj, be, bs in zip(rj_runs, re_runs, rs_runs):
                                for sj, se in _align_balloon_run(bj, be):
                                    se_s = sanitize_latin1(se)
                                    if ok_ja(sj) and valid_latin_str(se_s):
                                        ss_map = dict(_align_balloon_run(bj, bs))
                                        ss_s = sanitize_latin1(ss_map.get(sj, se))
                                        record_pair(sj, se_s, ss_s if valid_latin_str(ss_s) else se_s)
                                        got_any = True
                        if got_any:
                            break

        bz_dir = os.path.join(repo_root, "build", "zeebo")
        with open(track3, "rb") as fh:
            pvd = read_sec(fh, 45016)
            if pvd[1:6] != b"CD001":
                return {}, {}, {}, {}
            root_lba, root_sz = struct.unpack_from("<I", pvd, 158)[0], struct.unpack_from("<I", pvd, 166)[0]
            root = list_dir(fh, root_lba, root_sz)
            if "1ST_READ.BIN" in root:
                scan_blob(read_iso_file(fh, *root["1ST_READ.BIN"]), (0x8C010000,))
            if "SONICADV" in root:
                sa_dir = list_dir(fh, *root["SONICADV"])

                # 1. Varre os 20 bancos de mensagens NPC/Tikal (*_MES_*_{J,E,S}.BIN <-> build/zeebo/*_mes_*.bin)
                if os.path.isdir(bz_dir):
                    for fn in sorted(os.listdir(bz_dir)):
                        if "mes" not in fn.lower() or not fn.lower().endswith(".bin"):
                            continue
                        stem = fn[:-4].upper()
                        if f"{stem}_J.BIN" not in sa_dir or f"{stem}_E.BIN" not in sa_dir or f"{stem}_S.BIN" not in sa_dir:
                            continue
                        jp_rows = _parse_field_messages(open(os.path.join(bz_dir, fn), "rb").read())
                        uj_rows = _parse_field_messages(read_iso_file(fh, *sa_dir[f"{stem}_J.BIN"]))
                        ue_rows = _parse_field_messages(read_iso_file(fh, *sa_dir[f"{stem}_E.BIN"]))
                        us_rows = _parse_field_messages(read_iso_file(fh, *sa_dir[f"{stem}_S.BIN"]))

                        body_en: dict[bytes, str] = {}
                        body_es: dict[bytes, str] = {}
                        for rj, re_, rs in zip(uj_rows, ue_rows, us_rows):
                            for bj, be, bs in zip(rj, re_, rs):
                                for sj, se in _align_balloon_run(bj, be):
                                    se_s = sanitize_latin1(se)
                                    if valid_latin_str(se_s):
                                        body_en[_norm_jp_bytes(sj)] = se_s
                                for sj, ss in _align_balloon_run(bj, bs):
                                    ss_s = sanitize_latin1(ss)
                                    if valid_latin_str(ss_s):
                                        body_es[_norm_jp_bytes(sj)] = ss_s

                        for r_i, rj in enumerate(jp_rows):
                            for b_i, bj in enumerate(rj):
                                fb_en = dict(_align_balloon_run(bj, ue_rows[r_i][b_i])) if (r_i < len(ue_rows) and b_i < len(ue_rows[r_i])) else {}
                                fb_es = dict(_align_balloon_run(bj, us_rows[r_i][b_i])) if (r_i < len(us_rows) and b_i < len(us_rows[r_i])) else {}
                                for sj in bj:
                                    b_ja = sj[1:] if sj[:1] in (b"\t", b"\a") else sj
                                    if not b_ja or not any(c >= 0x80 for c in b_ja):
                                        continue
                                    h = fnv1a_64(b_ja)
                                    nk = _norm_jp_bytes(sj)
                                    if nk in body_en:
                                        en_by_hash[h] = body_en[nk]
                                    elif sj in fb_en:
                                        se_s = sanitize_latin1(fb_en[sj])
                                        if valid_latin_str(se_s):
                                            en_by_hash[h] = se_s
                                    if nk in body_es:
                                        es_by_hash[h] = body_es[nk]
                                    elif sj in fb_es:
                                        ss_s = sanitize_latin1(fb_es[sj])
                                        if valid_latin_str(ss_s):
                                            es_by_hash[h] = ss_s

                # 2. Varre todos os modulos .PRS relevantes
                for fn, (flba, fsz) in sorted(sa_dir.items()):
                    if not fn.endswith(".PRS"):
                        continue
                    low = fn[:-4].lower()
                    if not low.startswith(("ev", "b_", "stg", "adv", "al_", "advertise", "summary", "minicart", "shooting", "sboard", "tikal", "hint")):
                        continue
                    blob = unpack_prs(read_iso_file(fh, flba, fsz))
                    if blob:
                        scan_blob(blob)

                # 3. Alinha as 7 historias de SUMMARY.PRS (tabela [7][5] em 0x3460, base 0x8C900000)
                sum_c_path = os.path.join(repo_root, "modules", "summary", "summary.c")
                sum_inc_path = os.path.join(repo_root, "build", "gen", "modules", "summary", "summary", "text.inc")
                if "SUMMARY.PRS" in sa_dir and os.path.isfile(sum_c_path) and os.path.isfile(sum_inc_path):
                    sum_b = unpack_prs(read_iso_file(fh, *sa_dir["SUMMARY.PRS"]))
                    if len(sum_b) > 0x9000:
                        sum_c = open(sum_c_path, encoding="utf-8").read()
                        sum_inc = parse_text_inc(sum_inc_path)
                        b_sum = 0x8C900000
                        ptrs35 = struct.unpack_from("<35I", sum_b, 0x3460)
                        usa_char_order = ["sonic", "tails", "knuckles", "amy", "big", "e102", "supersonic"]
                        for tk, (_pt_h, en_h, es_h) in SUMMARY_REUSED_HEADERS.items():
                            if tk in sum_inc:
                                hh = fnv1a_64(sum_inc[tk])
                                en_by_hash[hh] = en_h
                                es_by_hash[hh] = es_h
                        for ch_i, cn in enumerate(usa_char_order):
                            m_lines = re.search(rf"char \*{cn}_summary_lines\[\d+\] = \{{([^}}]+)\}};", sum_c, re.S)
                            m_pgs = re.search(rf"struct summary_page {cn}_summary_pages\[\d+\] = \{{(.*?)\n\}};", sum_c, re.S)
                            if not m_lines or not m_pgs:
                                continue
                            toks_all = re.findall(r'(TEXT_\d+|"")', m_lines.group(1))
                            p_ja, p_en, _, p_es, _ = ptrs35[ch_i * 5:(ch_i + 1) * 5]
                            pg_specs = re.findall(r"\{[0-9.]+F,\s*(\d+),\s*&" + cn + r"_summary_lines\[(\d+)\]\}", m_pgs.group(1))
                            for pg_i, (cnt_s, idx_s) in enumerate(pg_specs):
                                toks = toks_all[int(idx_s):int(idx_s) + int(cnt_s)]
                                idx0 = 0
                                while idx0 < len(toks) and (toks[idx0] == '""' or toks[idx0] in SUMMARY_REUSED_HEADERS):
                                    idx0 += 1
                                body_toks = [t for t in toks[idx0:] if t != '""' and t not in SUMMARY_REUSED_HEADERS]
                                if not body_toks:
                                    continue
                                has_hdr = any(t in SUMMARY_REUSED_HEADERS for t in toks[:idx0])

                                def rd_sum_pg(pp: int) -> list[str]:
                                    _, lcnt, lptr = struct.unpack_from("<III", sum_b, (pp - b_sum) + pg_i * 12)
                                    lptrs = struct.unpack_from(f"<{lcnt}I", sum_b, lptr - b_sum)
                                    return [sanitize_latin1(sum_b[p - b_sum:sum_b.find(b"\x00", p - b_sum)]) for p in lptrs]

                                for lang_map, pp in ((en_by_hash, p_en), (es_by_hash, p_es)):
                                    clean_w = [x.strip() for x in rd_sum_pg(pp) if x.strip()]
                                    if has_hdr and len(clean_w) > 1:
                                        hdr_Count = sum(1 for t in toks[:idx0] if t in SUMMARY_REUSED_HEADERS)
                                        hdr_kws = (
                                            "calls me", "llaman", "call me", "llamarme",
                                            "Code name", "clave", "said my name", "name, the man",
                                            "Dr. Robotnik", "Dr. Eggman", "created by", "creado por",
                                            "my master", "mi amo", "orders are absolute", "indiscutibles",
                                            "go to the cell", "ir a la celda", "coger el pájaro",
                                            "siguiente misión", "That is my next mission",
                                            "I am E-102", "Soy E-102", "erased", "borré",
                                            "registry", "registro", "discretion", "volition", "voluntad",
                                            "rescue the animals", "rescatar a los animales",
                                            "energetic", "energía", "cute and cheerful", "alegre",
                                            "Sonic the Hedgehog", "Miles Prower", "guardian", "guardián",
                                        )
                                        skip = 1
                                        max_skip = min(len(clean_w) - 1, max(hdr_Count + 1, 4))
                                        while skip < max_skip and any(k in clean_w[skip] for k in hdr_kws):
                                            skip += 1
                                        clean_w = clean_w[skip:]
                                    for t, fl in zip(body_toks, _fit_summary_lines(clean_w, len(body_toks))):
                                        if t in sum_inc:
                                            lang_map[fnv1a_64(sum_inc[t])] = fl

    return en_by_hash, es_by_hash, en_by_norm, es_by_norm


def collect_all_languages(repo_root: str) -> tuple[dict[int, bytes], dict[int, bytes], dict[int, bytes]]:
    gen_root = os.path.join(repo_root, "build", "gen")
    pt_map: dict[int, bytes] = {}
    en_map: dict[int, bytes] = {}
    es_map: dict[int, bytes] = {}

    # 0. Se o disco USA Rev A local existir, carrega base oficial EN/ES (cutscenes, NPCs, dicas, resumos)
    usa_en, usa_es, usa_en_norm, usa_es_norm = extract_usa_disc_en_es(repo_root)
    for h, s in usa_en.items():
        en_map[h] = s.encode("utf-8")
    for h, s in usa_es.items():
        es_map[h] = s.encode("utf-8")

    # 0b. Carrega corpus versionado PT-BR + complementos EN/ES (ptbr_dialog.json), se presente
    dialog_json = os.path.join(repo_root, "ports", "zeebo", "tools", "ptbr_dialog.json")
    if os.path.isfile(dialog_json):
        extra_db = json.loads(open(dialog_json, encoding="utf-8").read())
        for h_hex, row in extra_db.items():
            h_int = int(h_hex, 16)
            if row.get("pt"):
                enc_pt = _ascii_fold(row["pt"]).encode("utf-8")
                if 0 < len(enc_pt) < 500:
                    pt_map[h_int] = enc_pt
            if h_int not in en_map and row.get("en"):
                enc_en = _ascii_fold(row["en"]).encode("utf-8")
                if 0 < len(enc_en) < 500:
                    en_map[h_int] = enc_en
            if h_int not in es_map and row.get("es"):
                enc_es = _ascii_fold(row["es"]).encode("utf-8")
                if 0 < len(enc_es) < 500:
                    es_map[h_int] = enc_es

    # 0c. Reflui o resumo: o PT vem do paragrafo inteiro, precisa caber nos slots do JP
    _reflow_pt_summary(repo_root, gen_root, pt_map)

    def register_raw_sjis(target: dict[int, bytes], sjis_bytes: bytes, text_utf8: str):
        if not sjis_bytes:
            return
        body = sjis_bytes[1:] if sjis_bytes[0] in (9, 7) else sjis_bytes
        if not body:
            return
        enc = text_utf8.encode("utf-8")
        if 0 < len(enc) < 500:
            target[fnv1a_64(body)] = enc

    # 1. Registra os cabecalhos reutilizaveis de summary.c em PT-BR/EN/ES
    sum_inc_path = os.path.join(gen_root, "modules", "summary", "summary", "text.inc")
    if os.path.isfile(sum_inc_path):
        sum_inc = parse_text_inc(sum_inc_path)
        for tk, (pt_s, en_s, es_s) in SUMMARY_REUSED_HEADERS.items():
            if tk in sum_inc:
                register_raw_sjis(pt_map, sum_inc[tk], pt_s)
                register_raw_sjis(en_map, sum_inc[tk], en_s)
                register_raw_sjis(es_map, sum_inc[tk], es_s)

    # 2. Registra as 6 mensagens dinamicas de playable.c ("\t<nome> プレイ可能！")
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

    # 3. Varre todos os text.inc: aplica fallback normalizado USA (\n\x07 / \n\t) + CURATED_TRILINGUAL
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
            h_raw = fnv1a_64(body_b)
            nk = _norm_jp_bytes(raw_b)
            if h_raw not in en_map and nk in usa_en_norm:
                en_map[h_raw] = usa_en_norm[nk].encode("utf-8")
            if h_raw not in es_map and nk in usa_es_norm:
                es_map[h_raw] = usa_es_norm[nk].encode("utf-8")
            try:
                jp_str = body_b.decode("cp932")
            except UnicodeDecodeError:
                continue
            jp_norm = jp_str.replace("\n\t", "\n").replace("\n\x07", "\n").replace("\x07", "")
            tup = (CURATED_TRILINGUAL.get(jp_str) or
                   CURATED_TRILINGUAL.get(jp_norm) or
                   CURATED_TRILINGUAL.get(jp_norm.rstrip("\n")) or
                   CURATED_TRILINGUAL.get(jp_norm.strip(" ")))
            if tup is not None:
                for dst_m, txt in ((pt_map, tup[0]), (en_map, tup[1]), (es_map, tup[2])):
                    if jp_str.endswith("\n") and not txt.endswith("\n"):
                        txt = txt + "\n"
                    txt = txt.replace("\n\t", "\n")
                    register_raw_sjis(dst_m, body_b, txt)

    # 4. Garantia final: reflui dialogos PT para os slots do JP e forca Latin-1.
    #    (o corporate do CURATED_TRILINGUAL nao passa por _ascii_fold na entrada)
    for p in sorted(glob.glob(os.path.join(gen_root, "**", "text.inc"), recursive=True)):
        rel = os.path.relpath(p, gen_root).replace("\\", "/")
        if any(rel.startswith(sd) for sd in skip_dirs) or "textures" in rel:
            continue
        for _, raw_b in parse_text_inc(p).items():
            if not any(b >= 0x80 for b in raw_b):
                continue
            body_b = raw_b[1:] if raw_b[0] in (9, 7) else raw_b
            h_raw = fnv1a_64(body_b)
            enc = pt_map.get(h_raw)
            if not enc:
                continue
            cur = _ascii_fold(enc.decode("utf-8"))
            new = _reflow_one(raw_b, cur)
            if new != enc.decode("utf-8"):
                pt_map[h_raw] = new.encode("utf-8")
    for m in (pt_map, en_map, es_map):
        for h, enc in list(m.items()):
            folded = _ascii_fold(enc.decode("utf-8"))
            if folded != enc.decode("utf-8"):
                m[h] = folded.encode("utf-8")
    for m in (pt_map, en_map, es_map):
        _reflow_by_width(m)

    # 5. Resumo traduzido por pagina (summary_pt.json, gerado por sa1_summary_pt.py).
    #    Manda neste texto: o corpus geral traduzia linha a linha e repetia/deslocava
    #    o paragrafo; aqui cada pagina foi traduzida inteira para os mesmos slots.
    sum_pt = os.path.join(repo_root, "ports", "zeebo", "tools", "summary_pt.json")
    if os.path.isfile(sum_pt):
        try:
            page_db = json.loads(open(sum_pt, encoding="utf-8").read())
        except ValueError:
            page_db = {}
        for h_hex, txt in page_db.items():
            enc = _ascii_fold(txt).encode("utf-8")
            if 0 < len(enc) < 500:
                pt_map[int(h_hex, 16)] = enc

    # 6. Remove hashes falsos-positivos da varredura binaria de .PRS US (frances/alemao orfaos)
    #    e alinha os 10 slots da tela de instrucoes de Chao Race (content.c / al_main) em PT/EN/ES,
    #    trocando o byte de marcador 0xA1 do disco US (que virava '¡' em ingles) por "- ".
    dead_usa_hashes = (
        0x127FF106C1735F5C, 0x17B1A64E06034AA7, 0x1CD614121B69ABF0, 0x1E46D8CE9B6B6809,
        0x1E52FDB89404C9BC, 0x5E3E3625F6A50734, 0x5FB78A1CBBD908D0, 0x98EA324C7D9D13F6,
        0xA6EA21D38AEEB461, 0xCAAD5BEB5B8BA116, 0xEB0C5ED5BE5FC73F, 0xEBB3CDE93307A59E,
    )
    for dh in dead_usa_hashes:
        en_map.pop(dh, None)
        es_map.pop(dh, None)

    chao_race_help = {
        0x22A81250CCD33F49: (
            "[Corrida Chao]",
            "[Chao Race]",
            "[Carrera de Chao]",
        ),
        0xE924D035CDF73E63: (
            "- Coloque seu Chao na corrida e\n  dispute quem chega primeiro ao fim!",
            "- Let your Chao enter a race,\n  and aim for the goal!",
            "- ¡Deja a tu Chao participar en\n  una carrera hacia la meta!",
        ),
        0x35F1F00412D599BF: (
            "- Na [Corrida Chao - Joia -],\n  se você chegar em 1º lugar,",
            "- In Chao Race -Jewel-,\n  if you come in 1st place,",
            "- En la Carrera Chao -Joya-,\n  si llegas en 1er lugar,",
        ),
        0x7D6F0FAF1AB801B8: (
            "  ganhará um Pingente de Joia.",
            "  you will get a Jewel Pendant.",
            "  ¡ganarás un Colgante Joya!",
        ),
        0xE60392CCF72231D3: (
            "- Torça pelo seu Chao! Ao torcer\n  quando o seu Chao piscar,",
            "- Cheer for your Chao! When you\n  cheer while your Chao flashes,",
            "- ¡Anima a tu Chao! Si lo animas\n  justo cuando tu Chao destella,",
        ),
        0xAE121F8A11D5545A: (
            "  ele dará uma arrancada!\n  Torcer: Botões A, B, X ou Y",
            "  it will dash a little faster.\n  Cheer: A, B, X, Y Buttons",
            "  correrá un poco más rápido.\n  Animar: Botones A, B, X, Y",
        ),
        0x88A6A5A08A8827FB: (
            "- Mova o cursor triangular para\n  mudar a câmera e escolher o Chao",
            "- Move the triangular cursor to\n  switch cameras and pick the Chao",
            "- Mueve el cursor triangular para\n  cambiar la cámara y elegir el Chao",
        ),
        0x45D0512C58224211: (
            "  que deseja acompanhar.\n  Câmera: Botões direcionais",
            "  you wish to watch.\n  Camera: Directional Buttons",
            "  que quieres ver.\n  Cámara: Botón direccional",
        ),
        0xE2DD6150CF248303: (
            "- Se remover o Cartão de Memória,\n  o resultado não será salvo.",
            "- If you remove the Memory Card,\n  race results will not be saved.",
            "- Si sacas la Tarjeta de Memoria,\n  no se guardará el resultado.",
        ),
        0x6E2C05DC3C477AB9: (
            "  Reinsira o Cartão, volte ao\n  Jardim Chao e inscreva-se de novo.",
            "  Re-insert the Memory Card, return\n  to the Chao Garden and enter again.",
            "  Vuelve a insertar la Tarjeta, ve\n  al Jardín Chao y participa de nuevo.",
        ),
    }
    for ch_h, (pt_s, en_s, es_s) in chao_race_help.items():
        pt_map[ch_h] = pt_s.encode("utf-8")
        en_map[ch_h] = en_s.encode("utf-8")
        es_map[ch_h] = es_s.encode("utf-8")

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
    # Arquivo temporario + os.replace: inode novo, sem alterar uma instalacao que tenha hard link
    # para este arquivo (release.sh usa ln para os arquivos nao-.mod).
    tmp_path = dst_path + ".tmp"
    with open(tmp_path, "wb") as fh:
        fh.write(idx_buf)
        fh.write(pool)
    os.replace(tmp_path, dst_path)
    return cnt, len(idx_buf) + len(pool)


FIT_PX = 504   # a janela e uma textura de 512 px; margem para o espacamento final


def _fit_px(m: dict[int, bytes], widths: list[int], limit: int = FIT_PX) -> tuple[int, int]:
    """Ajusta as falas a janela de mensagens SEM mexer no ritmo das quebras manuais.

    1. Linha mais larga que `limit` px: o que estoura vai para uma linha propria, quebrando em
       palavra (o renderer, sem isto, quebraria no meio da palavra e seguiria com a proxima
       quebra manual: mesmo numero de linhas, so que alinhado a palavra). As outras linhas ficam iguais.
    2. Fala que ainda passa de 4 linhas (o maximo da janela): re-quebra o texto corrido em `limit` px.
    Pula o resumo (prefixo TAB, passo proprio) e textos com controles alem de quebra de linha.
    Devolve (falas com estouro tratado, falas re-quebradas por passar de 4 linhas)."""
    import audit_ptbr_lines as A
    split_n = rewrap_n = 0
    for h, enc in list(m.items()):
        cur = enc.decode("utf-8")
        if cur.startswith("\t") or any(ord(c) < 32 and c != "\n" for c in cur):
            continue
        trailing = cur.endswith("\n")
        lines = cur.rstrip("\n").split("\n")
        out: list[str] = []
        touched = False
        for ln in lines:
            while ln and A.line_px(ln, widths) > limit and " " in ln.strip():
                head = ln
                while " " in head and A.line_px(head, widths) > limit:
                    head = head.rsplit(" ", 1)[0]
                if not head or head == ln or A.line_px(head, widths) > limit:
                    break
                out.append(head.rstrip())
                ln = ln[len(head):].lstrip()
                touched = True
            out.append(ln)
        if touched:
            split_n += 1
        if len(out) > 4:
            flat = " ".join(l.strip() for l in out if l.strip())
            cand = A.wrap_px(flat, limit, widths)
            if len(cand) < len(out):
                out = cand
                rewrap_n += 1
                touched = True
        if touched:
            m[h] = ("\n".join(out) + ("\n" if trailing else "")).encode("utf-8")
    return split_n, rewrap_n


def main():
    repo = sys.argv[1] if len(sys.argv) > 1 else "."
    arg2 = sys.argv[2] if len(sys.argv) > 2 else os.path.join(repo, "build", "zeebo")
    out_dir = os.path.dirname(arg2) if arg2.endswith(".ztx") else arg2

    pt_map, en_map, es_map = collect_all_languages(repo)
    wpath = os.path.join(repo, "build", "gen", "src", "system", "util", "font_widths.inc")
    if os.path.isfile(wpath):
        widths = [int(x) for x in re.findall(r"\d+", open(wpath).read())]
        for nm, mp in (("ptbr", pt_map), ("en", en_map), ("es", es_map)):
            sp, rw = _fit_px(mp, widths)
            print(f"gen_loc: {nm}: {sp} falas com linha > {FIT_PX} px quebradas por palavra, {rw} re-quebradas (> 4 linhas)")
    else:
        print(f"gen_loc: AVISO: sem {wpath}; ajuste por largura em pixels pulado")
    for fname, mp in (("ptbr.ztx", pt_map), ("en.ztx", en_map), ("es.ztx", es_map)):
        dst = os.path.join(out_dir, fname)
        cnt, sz = write_zloc(dst, mp)
        print(f"gen_loc: {fname:9s} -> {cnt:4d} entradas ({sz:6d} B) em {dst}")


if __name__ == "__main__":
    main()
