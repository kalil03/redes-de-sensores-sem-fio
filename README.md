# contador de passagem

dois sensores na mesma porta, um de cada lado. se a pessoa passa pelo **no 1 e depois pelo no 2**, entrou. se passa pelo **no 2 e depois pelo no 1**, saiu. no celular aparecem os dois totais e a hora das ultimas passagens.

Projeto da disciplina CD36O · UTFPR Campo Mourao.

```text
fora                  porta                  dentro
            [no 1]  ────────→  [no 2]        entrada
            [no 1]  ←────────  [no 2]        saida
```

## codigo desta branch

Cada placa tem seu codigo inteiro em um arquivo: `no1/no1.ino`,
`no2/no2.ino` e `gateway/gateway.ino`. Abra esses arquivos diretamente na
Arduino IDE. Nao precisa preparar nem copiar cabecalhos.

O protocolo usa campos diretos, como nos exemplos da aula: origem, destino,
tipo, sequencia e valor. O sexto byte e o CRC-8 em software que ja existia.
As tres placas precisam ser regravadas juntas: o formato anterior e diferente.

O fluxo de envio esta em `enviaComAck()`:

1. `esperaCanalLivre()` chama `carrierSense()` antes do RTS.
2. `carrierSense()` reinicia a escuta, espera 200 us e chama `testCarrier()`.
   Verdadeiro significa que o canal parece livre.
3. Envia RTS e espera CTS. So depois do CTS envia o dado e espera ACK.
4. Se falhar, espera um tempo aleatorio e repete, ate cinco tentativas.

`atende()` responde RTS com CTS e dado com ACK. Dado repetido recebe outro
ACK, sem executar a aplicacao outra vez. O gateway repassa ao outro no e
avisa ao remetente se o repasse foi confirmado.

A reserva agora e apenas local, entre quem pediu e quem concedeu o CTS.
Nao ha NAV de terceiros nem a estrutura de estatisticas da versao anterior.
O sensor usa `pulseIn()` com limite de 30 ms, fora das trocas ja autorizadas.
O canal continua 103, e o painel continua recebendo o mesmo formato `APP`.

O carrier sense pode nao detectar ruido fraco e nao garante entrega.
Esta versao precisa do teste com as tres placas, primeiro sem interferencia.

## na bancada

| placa | onde fica | o que faz |
|---|---|---|
| 0x2d · no 1 | lado de fora | mede o primeiro ponto de quem entra |
| 0x32 · no 2 | lado de dentro | mede o primeiro ponto de quem sai |
| 0x2a · gateway | USB do computador | repassa os dados entre os nos e envia as leituras pela serial |

Monte os sensores em dois pontos sucessivos do trajeto, apontados de lado. Deixe uma superficie fixa no fundo de cada feixe. Com a porta vazia, confira no painel se os dois medem **70 cm ou mais**. No HC-SR04, VCC vai em 5V, GND em GND, TRIG em D3 e ECHO em D2.

## quando conta

1. Com os dois pontos livres, o contador fica pronto. Uma leitura de **60 cm ou menos** marca presenca. O intervalo ate 70 cm evita que uma pequena oscilacao troque o estado.
2. O primeiro sensor marca o inicio. O outro completa a passagem quando acusa presenca de **150 ms a 4 s** depois. A ordem vem dos registros do gateway. Uma pessoa pode sair do primeiro feixe antes de chegar ao segundo.
3. Depois de contar, os dois precisam voltar a marcar livre. Ficar parado diante de um sensor gera uma unica ativacao. Uma leitura invalida cancela o par em andamento. Ao reiniciar, o servidor espera a porta livre e conserva os totais no SQLite.

Esses limites sao o ponto de partida pra bancada. O teste e de **uma pessoa por vez**. Duas pessoas coladas, feixes sobrepostos ou atraso no radio podem esconder ou inverter a ordem. Entradas e saidas sao totais acumulados desde o inicio do banco.

## rodar em outro pc

O [guia de instalacao](docs/instalacao.md) tem o passo a passo pra Linux e Windows, incluindo gravacao na Arduino IDE, porta USB, firewall e copia do historico. Na primeira vez com esta versao, grave os tres sketches. Depois, com as placas ja gravadas, basta alimentar os nos e conectar o gateway ao PC.

```bash
git clone --branch mudanca https://github.com/kalil03/redes-de-sensores-sem-fio.git
cd redes-de-sensores-sem-fio
python3 -m venv .venv
.venv/bin/python -m pip install -r servidor/requirements.txt
.venv/bin/python -m serial.tools.list_ports -v
.venv/bin/python -m servidor.app --serial /dev/ttyUSB2 --host 0.0.0.0
```

Troque `/dev/ttyUSB2` pela porta do gateway. Abra `http://127.0.0.1:5000` no PC. No celular, use o Wi-Fi da mesma rede e abra `http://IP_DO_PC:5000`. O historico fica em `servidor/instance/leituras.sqlite3`. Leituras antigas de distancia continuam disponiveis. A contagem comeca com as passagens observadas pela nova versao.

## como o dado chega

O no mede a distancia e avisa o gateway assim que a leitura muda de faixa. O gateway repassa ao outro no, avisa o remetente sobre a entrega e escreve a leitura na USB. O servidor Flask reconhece a sequencia, grava a passagem e atualiza o painel. O contador usa as leituras recebidas pelo gateway. A coluna de repasse mostra se o outro no confirmou o salto.

Os tres radios usam o **canal 103**. Antes do RTS, o transmissor escuta o canal. Recebido o CTS, envia o dado e espera o ACK. Cada quadro tem 6 bytes e CRC-8 em software. A sequencia evita processar duas vezes um dado retransmitido. Os tempos e o backoff estao no [protocolo](PROTOCOLO.md).

## conferir uma passagem

Com os sensores livres, passe um livro a uns 30 cm do no 1 e depois do no 2. Confira uma entrada. Libere os dois e repita ao contrario pra conferir uma saida. Pare o livro diante de um unico sensor e confira se os totais ficam parados.

Pra testar a regra sem placas, na raiz do repo:

```bash
.venv/bin/python -m unittest servidor.test_passagem servidor.test_app scripts.test_valida_handshake -v
```

A regra de contagem foi testada em software. A validacao da porta com pessoas depende de corrigir a montagem e conferir o eco dos dois sensores. Para a apresentacao, repetir a mesma caminhada em canal limpo, com outras equipes, com ruido e no canal do Wi-Fi indicado pelo professor. Comparar as passagens observadas com os totais do painel e as retransmissoes do log.
