#!/usr/bin/env python3
"""Compila a tabela binaria de localizacao PT-BR (ptbr.ztx, formato ZLOC v1).

Uso:
  python3 ports/zeebo/tools/gen_ptbr.py <REPO_ROOT> <OUT_ZTX>

Lê todos os arquivos build/gen/**/text.inc, extrai os bytes Shift-JIS exatos de
cada string (removendo eventual byte de controle inicial '\\t' ou '\\a', que o
zloc_translate preserva em tempo de execucao), aplica o dicionario PT-BR curado
(avisos de VMU/sistema, desbloqueio de personagens, dicas de todos os 10 chefes,
esferas da Tikal em todas as fases de acao stg01..stg12, itens/chaves/NPCs dos
Adventure Fields e cenas principais da historia) e grava o indice ordenado por
hash FNV-1a de 64 bits (busca binaria O(log N) em ~27 KB de RAM no Zeebo).
"""
import glob
import os
import re
import struct
import sys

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


# Dicionario curado: texto japones decodificado (sem byte de controle inicial \t ou \a) -> UTF-8 PT-BR
CURATED_PTBR = {
    # --- Avisos de Sistema / VMU / Memory Card (advertise) ---
    "テスト": "Teste",
    "警告メッセージのサンプルです": "Exemplo de mensagem de aviso.",
    "保存に失敗しました。": "Falha ao salvar o jogo.",
    "メモリーカードが": "O cartão de memória não está",
    "正しく差し込まれていません。": "inserido corretamente.",
    "メモリーカードの準備ができていません。": "O cartão de memória não está pronto.",
    "このままゲームを開始した場合ファイルを保存": "Se iniciar o jogo assim, não será",
    "することができません。": "possível salvar o seu progresso.",
    "ファイルを保存するためにはコントローラに": "Para salvar o progresso, insira um",
    "メモリーカードを差し込む必要があります。": "cartão de memória no controle.",
    "新しいファイルを保存するための空き容量が": "Não há espaço livre suficiente",
    "ありません。": "para criar um novo arquivo.",
    "このままゲームを開始した場合ファイルを": "Se iniciar o jogo agora, não será",
    "保存することができません。": "possível salvar o arquivo.",
    "新しいファイルを保存するためには１０の": "São necessários 10 blocos livres",
    "空きブロックが必要です。": "para salvar um novo arquivo.",

    # --- Desbloqueio de Personagens Jogaveis (playable.c sprintf) ---
    "ソニック プレイ可能！": "Sonic agora está disponível!",
    "テイルス プレイ可能！": "Tails agora está disponível!",
    "ナックルズ プレイ可能！": "Knuckles agora está disponível!",
    "エミー プレイ可能！": "Amy agora está disponível!",
    "Ｅ－１０２ プレイ可能！": "E-102 Gamma agora está disponível!",
    "ビッグ プレイ可能！": "Big agora está disponível!",

    # --- Itens de Nivel / Dica Knuckles ---
    "こっちよ！": "Por aqui!",
    "レベルアップルアー！": "Isca de Nível Superior!",
    "これで大物がねらえるよ。": "Agora você pode pescar peixes enormes!",

    # --- Dicas de Todos os 10 Chefes (b_*) ---
    "ジャンプ中に、もう一度ジャンプボタン\nを押して、ホーミングアタックよ！":
        "Aperte o botão de pulo outra vez no ar\npara usar o Homing Attack!",
    "アタマにあるコアを狙って。":
        "Mire no núcleo na cabeça dele!",
    "カオスのスキをついてアタマを\n攻撃するのよ！":
        "Aproveite a brecha do Chaos e\nataque a cabeça dele!",
    "コアを攻撃するにはパンチではなく\n滑空や回転アタックを使うのよ":
        "Para atingir o núcleo, use o planeio\nou o ataque giratório!",
    "破裂した小さな水のカタマリはパンチで\n弾き返すことが出来るわ。":
        "Você pode rebater as pequenas esferas\nde água com seus socos!",
    "カオスが沼からアタマを出す時が攻撃するチャンスよ！":
        "Ataque quando o Chaos tirar a cabeça do pântano!",
    "カオスを凍らせることができれば…。\n凍らせる方法を考えて。":
        "Se ao menos pudéssemos congelar o Chaos...\nPense num jeito de congelá-lo!",
    "エッグマンの出す衛星をカオスの口の中\nに投げ入れて！":
        "Jogue as sondas congelantes do Eggman\ndentro da boca do Chaos!",
    "そうすれば、カオスは凍って無防備に\nなる。そのときが攻撃のチャンスよ！":
        "Assim o Chaos ficará congelado e\ndesprotegido. Hora de atacar!",
    "カエルのいるところに向かってルアーを\n投げ入れるのよ":
        "Lance a isca bem na direção\nonde o Froggy está!",
    "カオスが近づいた時がチャンスよ！":
        "Quando o Chaos chegar perto, é a sua chance!",
    "カエルのいるところに向かってルアーを\n投げ入れて！":
        "Lance a isca onde o Froggy está!",
    "スピードが最高速になったとき、\nあなたは光の矢になるわ。":
        "Ao atingir a velocidade máxima,\nvocê se tornará uma flecha de luz!",
    "その状態でカオスに体当たりよ！":
        "Atingindo essa velocidade, avance contra o Chaos!",
    "後ろにある弱点をねらうのよ":
        "Mire no ponto fraco nas costas dele!",
    "エッグモービルの本体が弱点よ、近づいたときに攻撃して":
        "O casco do Eggmóvel é o ponto fraco! Ataque quando ele descer!",
    "まずは足を狙ってバランスを崩すのよ":
        "Primeiro acerte as pernas para fazê-lo perder o equilíbrio!",
    "足を攻撃するだけじゃだめ、コクピットを狙うのよ":
        "Não basta acertar as pernas — mire na cabine do Eggman!",
    "エネルギーが集中している向こう側にエッグマンがいるわ":
        "O Eggman está do outro lado, onde a energia está se concentrando!",
    "関節を狙って連続ホーミングアタックよ":
        "Use Homing Attacks seguidos nos segmentos para atravessar!",
    "そうすればエッグマンのコックピットまで届くはず":
        "Assim você conseguirá alcançar a cabine do Eggman!",
    "回転している針の上に乗ればコックピットまで届きそうよ":
        "Suba nos discos giratórios com espinhos para alcançar a cabine!",
    "気をつけて、何かたくらんでいるわ":
        "Cuidado! Ele está tramando um último golpe!",
    "きっとどこかに弱点があるはずよ":
        "Deve haver um ponto fraco em algum lugar!",
    "弱点が見つかるまで攻撃を続けて":
        "Continue atacando até expor o ponto fraco na cabeça!",

    # --- Itens, Chaves e Avisos dos Adventure Fields (adv00..02) ---
    "チャオカード…\nチャオスタジアム会員のしるし":
        "Cartão Chao...\nComprovante de sócio do Estádio Chao.",
    "社員カード…\nこれであのビルに入ることができる":
        "Crachá de Funcionário...\nCom isto posso entrar naquele prédio!",
    "ＩＤ確認":
        "Identidade confirmada.",
    "氷の石…どこかのカギみたいだ、\nミスティックルーインで使うのかな":
        "Pedra de Gelo... Parece uma chave.\nTalvez sirva em Mystic Ruins!",
    "風の石…どこかのカギみたいだ、\n同じ模様を探さなきゃ":
        "Pedra do Vento... Parece uma chave.\nPreciso achar o pedestal com este símbolo!",
    "金の石像…どこかのカギみたいだ":
        "Estátua Dourada... Parece abrir alguma passagem.",
    "銀の石像…どこかのカギみたいだ":
        "Estátua Prateada... Parece abrir alguma passagem.",
    "鍵が手から離れていく、、、。":
        "A chave está escapando das suas mãos...",
    "うまくはまらない。鍵が合わないようだ。":
        "Não encaixa. Parece ser a chave errada.",
    "カートパス…これでトゥインクル\nサーキットに入場できるみたい":
        "Passe de Kart... Com isto posso\nentrar no Twinkle Circuit!",
    "トゥインクルサーキットへようこそ！":
        "Bem-vindo ao Twinkle Circuit!",
    "トゥインクルパークへようこそ！":
        "Bem-vindo ao Twinkle Park!",
    "ただいまカップルサービス実施中":
        "Promoção especial para casais em vigor!",
    "イカしたカップル入場無料！":
        "Casais entram de graça hoje!",
    "トゥインクルサーキットがオープン！\nカートパスを持っている方は入場できます":
        "O Twinkle Circuit está aberto!\nApresente o Passe de Kart para entrar.",
    "トゥインクルパーク\nただいまメンテナンス中":
        "Twinkle Park:\nEm manutenção no momento.",
    "なんだこれ？":
        "O que é isto?",
    "自爆スイッチ…コレヲ押シタラ\n自爆シチャウ、と書いてある":
        "Botão de autodestruição... Diz aqui:\n\"Não aperte ou tudo explode\".",
    "スイッチオン！":
        "Interruptor ativado!",
    "スイッチを押したが何も起こらなかった":
        "Você apertou o botão, mas nada aconteceu.",
    "カエルくん,\nドコ行っちゃったのかなぁ～？":
        "Froggy...\nPara onde será que você foi?",
    "くそっ、エッグマンめ！":
        "Droga, maldito Eggman!",
    "早く 残りのカオスエメラルドを\n探さないと！":
        "Preciso encontrar logo o resto\ndas Esmeraldas do Caos!",
    "エッグマンのロボットめ！\n早く エミーを追いかけなきゃ！":
        "Aquele robô do Eggman levou a Amy!\nPreciso alcançá-los rápido!",
    "あたしたちは だいじょうぶ。\n心配しないで！":
        "Nós estamos bem.\nNão se preocupe!",
    "ソニック！\nエッグマンは見つかった？":
        "Sonic!\nVocê encontrou o Eggman?",
    "この部屋のどこかに、\n船の変形スイッチがあるはずよ。":
        "Deve haver um interruptor nesta sala\nque reverte a forma da nave!",
    "このスイッチを入れれば\nフロアにリングが出現するはずよ。":
        "Ative este interruptor para fazer\nanéis aparecerem no salão!",
    "近くにスカイデッキ入り口の\nスイッチがあるわ。探してみて。":
        "O botão de acesso ao Sky Deck está\npor perto. Procure ao redor!",
    "「スカイデッキ」の入り口を探して！":
        "Procure a entrada para o Sky Deck!",
    "「艦長室」に向って！":
        "Siga para a cabine do capitão!",
    "「スカイデッキ」の入り口を探して。\nマスターエメラルドはそこよ！":
        "Encontre a entrada do Sky Deck.\nA Esmeralda Mestre está lá!",
    "船の先で大事な友達が戦ってるわ。\n助けてあげて。":
        "Um grande amigo está lutando na proa\nda nave. Vá ajudá-lo!",
    "エッグマンは船の先へ\n逃げていったわ。いそいで！":
        "O Eggman fugiu para a frente da nave.\nDepressa!",
    "モノレール運行中。スイッチを押して\nモノレールを呼んでください。":
        "Monotrilho em operação. Aperte o\nbotão para chamar o vagão.",
    "『ホットシェルター』カラ\n外ニ出ルコトガ 可能…":
        "É possível sair para o exterior\natravés do Hot Shelter...",
    "「ブースター」ね。":
        "Propulsor a Jato obtido!",
    "ジャンプボタンを押しつづけると\n少しの間、宙に浮いていられるわ。":
        "Segure o botão de pulo para planar\nno ar por alguns instantes!",
    "「参式レーザー銃」よ。":
        "Canhão Laser Tipo 3 obtido!",
    "攻撃すると爆発が広がって、\n広範囲の敵を倒すことができるわ。":
        "Seus disparos causam explosões amplas\ncapazes de atingir vários inimigos!",
    "「戦士の羽」よ。":
        "Pena de Guerreira obtida!",
    "回転ハンマー攻撃ができるの。":
        "Agora você pode usar o Giro de Martelo!",
    "アクションボタンを押しながら\n方向キーをぐるぐる回してみて！":
        "Segure o botão de ação e gire o\ndirecional para rodar o martelo!",
    "「ホットシェルター」を抜ければ\n外へ出られそうよ。がんばって！":
        "Atravesse o Hot Shelter para sair\nda nave. Boa sorte!",
    "あなたの仲間なら\n「ホットシェルター」にいるわ。":
        "Seus companheiros estão presos\ndentro do Hot Shelter!",
    "はやく助け出してあげて。":
        "Vá resgatá-los depressa!",
    "どうした？\nなに モタモタしてんだ？":
        "Qual é o problema?\nPor que está demorando tanto?",
    "はやく エッグキャリアを\n追いかけないと！":
        "Precisamos perseguir o Egg Carrier\no quanto antes!",
    "緑色に輝く石を\nどっかで 見なかったか？":
        "Você viu uma pedra brilhando em\nverde por algum lugar?",
    "ごめん、ボクが\nちゃんと 持っていれば…":
        "Desculpe... Se eu tivesse segurado\na Esmeralda direito...",
    "\t石像が2つ、\n\t過去へのトビラ…":
        "Duas estátuas de pedra...\nO portal para o passado...",
    "\tトロッコが動くみたいね\n\tジャングルへ続いているらしいわ":
        "O vagão de mina está funcionando!\nEle leva direto para a selva.",
    "\tこの近くに\n\tテイルスの工房があるはずよ":
        "A oficina do Tails fica\nbem aqui perto!",
    "\tステーションスクエアへ行けば\n\t何かみつかるはず":
        "Se for para Station Square,\nvocê deve encontrar alguma pista!",
    "\t氷の模様をした石を\n\tどこかでみかけなかった？":
        "Você não viu uma pedra com símbolo\nde gelo em algum lugar?",

    # --- Esferas de Dica da Tikal nas 12 Fases de Acao (stg01..stg12) ---
    "ジャンプ中にもう一度": "Aperte o botão de pulo",
    "ジャンプボタンを押して。": "outra vez no ar!",
    "ホーミングアタックよ。": "Isso faz o Homing Attack!",
    "この１番パネルの上でジャンプすれば\n\t２番、３番のパネルまで行けるはずよ。":
        "Pule sobre o painel nº 1 para ser\n\tlançado em sequência até o 2 e o 3!",
    "１番以外はすぐにジャンプしないと\n\t落ちてしまうから気をつけて。":
        "Nos painéis após o nº 1, pule logo\n\tao tocar neles para não cair!",
    "ジャンプ中にもう一度ジャンプボタン！\n\tそれで簡単に敵を倒せるはずよ。":
        "Aperte pulo novamente no ar!\n\tAssim você derrota inimigos facilmente!",
    "あなたの探しているカエルは\n\tこの先にいるわよ。":
        "O sapo que você está procurando\n\testá mais adiante!",
    "どこかに隠れた通路があるばす。\n\t探してみて。":
        "Há uma passagem secreta escondida\n\tpor perto. Procure bem!",
    "どこかに隠れた通路があるばす。":
        "Deve haver uma passagem secreta aqui.",
    "探してみて。":
        "Procure ao redor!",
    "あなたの探しているロボットは\n\tこの先よ。":
        "O robô que você procura\n\testá logo à frente!",
    "風の力で、見えない道ができるはず。\n\t勇気を出してゲートをくぐってみて。":
        "A força do vento cria um caminho no ar.\n\tTenha coragem e atravesse o portal!",
    "上にあがっていけば、\n\t竜巻の外へ出られるはずよ。":
        "Continue subindo pelos destroços\n\tpara escapar do tornado!",
    "ダッシュリングをくぐれば、少しの間\n\t加速することができるわよ。":
        "Atravesse os anéis de impulso para\n\tganhar velocidade no ar!",
    "空を飛べばショートカットできる\n\t場所があるはず。探してみて。":
        "Voando alto você pode encontrar\n\tbons atalhos. Experimente!",
    "落ちないように、気をつけてね。":
        "Tome cuidado para não cair!",
    "落ちないように気をつけてね！":
        "Cuidado para não cair lá embaixo!",
    "困ったときは私を探してみて":
        "Se tiver dúvidas, procure por mim!",
    "困った時は私を探してみて。":
        "Quando precisar de ajuda, fale comigo!",
    "タルをぶつければ、ロボットを少しだけ":
        "Jogue barris no perseguidor para",
    "足止めすることができるわ。":
        "atrasá-lo por alguns instantes!",
    "あの風船につかまれば\n\tここから脱出できるわよ。":
        "Segure naquele balão para\n\tescapar daqui!",
    "あなたを追ってきたロボットが\n\t近くまで来ているはずよ。":
        "O robô que está perseguindo você\n\tjá está muito perto!",
    "あのロボットにつかまったら終わり。\n\t何としても逃げきって。":
        "Não deixe aquele robô agarrar você!\n\tFuja a todo custo!",
    "敵にロックオンされても、逃げまわれば":
        "Mesmo na mira do inimigo, continue",
    "大丈夫。がんばって。":
        "se movendo sem parar!",
    "敵にロックオンされても、逃げまわれば\n\t大丈夫。がんばって。":
        "Mesmo na mira do inimigo, continue\n\tse movendo sem parar!",
    "池には、カエル以外に":
        "Além do Froggy, há muitos peixes",
    "たくさんの魚がいるわよ。":
        "diferentes neste lago!",
    "敵を倒せば、\n\tカートに乗ることができるのよ":
        "Derrote o inimigo para assumir\n\to volante do kart!",
    "三つのボタンを全部押せば、\n\t奥にあるドアが開くはずよ":
        "Pise nos três botões para abrir\n\to portão ao fundo!",
    "リングをとればとるほど、":
        "Quanto mais anéis você pegar,",
    "カートのスピードは速くなるわ":
        "mais rápido o seu kart corre!",
    "ドラム缶に入ると、\n\tロボットに気づかれないみたいね":
        "Escondida dentro de um tambor,\n\to robô não consegue ver você!",
    "カート操作方法":
        "Controles do Kart:",
    "アクセル：ジャンプボタン\n\tブレーキ：アクションボタン":
        "Acelerar: Botão de Pulo\n\tFrear: Botão de Ação",
    "ヘリコプターにつかまれば、\n\tこの先に進めるはずよ。":
        "Agarre-se no helicóptero para\n\tatravessar para o outro lado!",
    "でも、プロペラは危険だから気をつけて。":
        "Mas cuidado com as hélices lá em cima!",
    "ヘリコプターのプロペラに気をつけて":
        "Cuidado com as hélices do helicóptero!",
    "車は危ないから気をつけてね":
        "Cuidado com os carros na avenida!",
    "地上には敵がたくさんいるわ\n\tできるだけ上の道を進んで":
        "Há muitos inimigos nas ruas lá embaixo.\n\tTente seguir pelo alto!",
    "ビルの上にあるタンクは\n\tパンチで壊すことができるわ":
        "Os tanques no topo dos prédios\n\tpodem ser quebrados no soco!",
    "パンチで壊せるものの中に\n\tエメラルドが隠されてることもあるの":
        "Fragmentos de Esmeralda podem estar\n\tescondidos dentro de objetos quebráveis!",
    "レーダーが激しく反応する場所に\n\tエメラルドのかけらがあるはずよ":
        "Onde o radar apitar mais rápido,\n\thá um fragmento de Esmeralda!",
    "レーダーが激しく反応する場所に\n\tエメラルドの欠片があるはずよ":
        "Onde o radar apitar mais rápido,\n\thá um fragmento de Esmeralda!",
    "敵の体内にエメラルドが隠れている\n\tこともあるわよ":
        "Às vezes um fragmento de Esmeralda\n\testá dentro de um inimigo!",
    "エメラルドは、土の中に\n\t埋まっていることもあるわ。":
        "Alguns fragmentos de Esmeralda\n\testão enterrados no chão!",
    "あやしい場所は掘って調べてみて。":
        "Cave nos pontos suspeitos para procurar!",
    "このロケットは縦に打ち出されるわ。\n\t最後の着地地点に気をつけて。":
        "Este foguete sobe na vertical.\n\tPreste atenção onde vai pousar!",
    "ダイナマイトを壊せば\n\t先に進めるわよ":
        "Destrua as dinamites para abrir\n\to caminho à frente!",
    "こっちは反対よ。もどって！":
        "Sentido errado! Volte para trás!",
    "L.Rボタンで\n\tカメラをまわすことができるわよ":
        "Use os botões L e R para\n\tgirar a câmera!",
    "敵を倒しながら、先に進むのよ。":
        "Derrote os inimigos para avançar!",
    "上昇する溶岩に気をつけて。":
        "Cuidado com a lava subindo!",
    "ロケットには、スイッチを押さないと\n\t出てこないものもあるみたい。":
        "Alguns foguetes só aparecem depois\n\tque você aciona um interruptor.",
    "風が強くなると、吹き飛ばされちゃう。":
        "Quando a ventania apertar, cuidado para não voar longe!",
    "船がスピードを上げる時は、\nどこかつかまる場所を探して。":
        "Quando a nave acelerar, segure-se\nem alguma barra!",
    "砲身の中身が弱点よ。":
        "O interior do canhão principal é o ponto fraco!",
    "砲身が水平になった時をねらって\nロケットを撃ち込んで！":
        "Espere o canhão nivelar e dispare\num míssil lá dentro!",
    "この制御レバーを押すか引くかすれば\n船の傾きをコントロールできるはずよ。":
        "Empurre ou puxe esta alavanca para\ncontrolar a inclinação do Egg Carrier!",
    "「警告！！」":
        "ALERTA!",
    "落下物に注意。":
        "Cuidado com queda de objetos!",
    "この奥にある鏡を操作すれば\n\t進むべき道がみつかるはずよ。":
        "Alinhe os espelhos mais à frente\n\tpara iluminar o caminho na escuridão!",
    "部屋に隠された３つのスイッチを押せば\n\t正面のトビラがひらくはずよ。":
        "Acione os 3 interruptores escondidos\n\tna sala para abrir a porta central!",
    "このスイッチを押せば\n\t水の高さが変化するわ。":
        "Aperte este interruptor para mudar\n\to nível da água!",
    "このスイッチで壁のパネルを光らせて。\n\t光ったパネルは歩くことができるのよ。":
        "Acenda os painéis na parede em ordem;\n\tvocê pode correr pelos painéis acesos!",
    "ツララにつかまってジャンプすれば\n\t背中の方向に飛び移ることができるわ。":
        "Segure nas estalactites de gelo e pule\n\tpara saltar para trás!",
    "ただし、長い間つかまっていると\n\tすべって落ちてしまうから気をつけて！":
        "Mas não segure por muito tempo ou\n\tvocê vai escorregar!",
    "凍らされても、何度かジャンプすれば\n\t脱出できるはずよ。":
        "Se ficar congelado, aperte pulo\n\tvárias vezes para quebrar o gelo!",
    "ジャンプ台でタイミングよく\n\tジャンプボタンを放すの。":
        "Solte o botão de pulo na ponta\n\tda rampa no tempo certo!",
    "岩を使えば氷を割ることができるわよ。":
        "Use as rochas para quebrar o gelo!",
    "ここは金庫よ。スイッチに乗れば、\n\tリングを預けられるわよ。":
        "Este é o cofre! Suba no botão\n\tpara depositar seus anéis.",
    "リングをたくさん預ければ、\n\tきっと道がひらけるはずよ。":
        "Acumule bastante anéis no cofre\n\tpara alcançar a Esmeralda no alto!",
    "この先の転送装置を使えば\n\tピンボールコースへ行けるわよ。":
        "Entre no teletransportador à frente\n\tpara jogar nas mesas de Pinball!",
    "ＬＲボタンで左右のフリッパーを\n\t操作する事ができます。":
        "Use os botões L e R para controlar\n\tos flippers esquerdo e direito!",
    "スイッチでエレベータが降りてきます。":
        "O botão faz o elevador descer.",
    "降りてくるまで、どこかへ隠れて。":
        "Esconda-se até o elevador chegar!",
    "この扉の中のどれかが正解よ。":
        "Uma destas portas é a saída certa!",
    "急いで正解のトビラをみつけて。":
        "Encontre a porta certa depressa!",
    "この中に隠れて、ゆっくり逃げるのよ。\n\tジャンプすれば外に出れるわ！":
        "Esconda-se aí dentro e avance devagar.\n\tPule quando quiser sair!",
    "走りながらハンマーをつかえば\n\tこの先も飛びこえられるはずよ":
        "Use o martelo em corrida para dar\n\tum grande salto adiante!",
    "台の上では、バランスをとらないと\n落ちてしまうわよ。":
        "Mantenha o equilíbrio sobre a plataforma\npara não cair!",
    "このハンドルをまわせば\nリフトが動くようね。":
        "Gire esta válvula para mover o elevador!",
    "ハンドルをつかんで、方向キーを\n左にまわせばトビラが開くようね。":
        "Segure a manivela e gire para a esquerda\npara abrir a comporta!",
    "「左１、右３」って書いてあるわ。":
        "Está escrito: \"1 para a esquerda, 3 para a direita\".",

    # --- Cenas Principais da Historia (ev0001, ev0002, ev0045, etc.) ---
    "Great! ごきげんだね！": "Demais! Agora a coisa ficou animada!",
    "なんだ？": "O que foi isso?!",
    "ハン！ 逃げるのか？": "Hah! Já vai fugir?",
    "やっと 見つけたぞ。\n": "Finalmente encontrei você!\n",
    "ほーっほっほっほっほ！": "Ho-ho-ho-ho-ho!",
    "「行うもの。其は 七つの混沌」":
        "\"Os servidores são os sete Caos...\"",
    "あら、こんにちわ。\n": "Oh, olá!\n",
    "あの…今のは…？": "Ei... o que você acabou de recitar?",
    "ああ…": "Ah...",
    "おばあちゃんが教えてくれた言葉よ。\n":
        " São palavras que minha avó me ensinou.\n",
    "絶対 忘れちゃいけないって。\n":
        "Ela disse para eu jamais esquecê-las.\n",
    "あのエメラルドの数と同じ…":
        "Sete... O mesmo número das Esmeraldas do Caos!",
    "エメラルド…": "As Esmeraldas...",
    "あなた、初めて お会いするわね。":
        "Acho que nunca nos vimos por aqui antes.",
    "お名前は なんて言うの？\n":
        "Qual é o seu nome?\n",
}


def collect_entries(repo_root: str) -> dict[int, bytes]:
    gen_root = os.path.join(repo_root, "build", "gen")
    by_hash: dict[int, bytes] = {}

    def register_raw_sjis(sjis_bytes: bytes, pt_utf8: str):
        if not sjis_bytes:
            return
        body = sjis_bytes
        if body[0] in (9, 7):  # '\t' or '\a'
            body = body[1:]
        if not body:
            return
        h = fnv1a_64(body)
        enc = pt_utf8.encode("utf-8")
        if 0 < len(enc) < 500:
            by_hash[h] = enc

    # 1. Registra as 6 mensagens dinamicas de playable.c ("\t<nome> プレイ可能！")
    play_inc = os.path.join(gen_root, "src", "progress", "playable", "text.inc")
    if os.path.exists(play_inc):
        pd = parse_text_inc(play_inc)
        suffix = pd.get("TEXT_7", b"")
        pt_names = {
            "TEXT_1": "Sonic agora está disponível!",
            "TEXT_2": "Tails agora está disponível!",
            "TEXT_3": "Knuckles agora está disponível!",
            "TEXT_4": "Amy agora está disponível!",
            "TEXT_5": "E-102 Gamma agora está disponível!",
            "TEXT_6": "Big agora está disponível!",
        }
        for tk, pt_msg in pt_names.items():
            if tk in pd and suffix:
                register_raw_sjis(pd[tk] + b" " + suffix, pt_msg)

    # 2. Varre todos os text.inc (exceto nomes internos de arquivo do cartao VMU)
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
            pt = CURATED_PTBR.get(jp_str) or CURATED_PTBR.get(jp_str.rstrip("\n")) or CURATED_PTBR.get(jp_clean)
            if pt is not None:
                # Preserva \n final se o original tinha e a traducao nao
                if jp_str.endswith("\n") and not pt.endswith("\n"):
                    pt = pt + "\n"
                # Remove \t internos apos \n caso o bloco seja centralizado por \t inicial
                pt = pt.replace("\n\t", "\n")
                register_raw_sjis(body_b, pt)

    return by_hash


def write_zloc(dst_path: str, entries: dict[int, bytes]):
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
    out = sys.argv[2] if len(sys.argv) > 2 else os.path.join(repo, "build", "zeebo", "ptbr.ztx")
    entries = collect_entries(repo)
    cnt, sz = write_zloc(out, entries)
    print(f"gen_ptbr: {cnt} entradas PT-BR gravadas em {out} ({sz} bytes)")


if __name__ == "__main__":
    main()
