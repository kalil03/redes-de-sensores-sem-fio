// Troca da aula: RTS -> CTS -> DADOS -> ACK.
// O MACAW completo tambem tem DS e outras regras; esta e a versao dos exemplos.
// Cada placa tem todo o programa neste arquivo.
#include <SPI.h>
#include <RF24.h>

// Identificacao da placa: gateway = 0, no 1 = 1, no 2 = 2.
#define MEU_ID 1
#define CANAL 103           // mesmo canal nas tres placas
#define TIMEOUT 100         // espera maxima por CTS ou ACK, em ms
#define TEMPO_RESERVA 300   // validade da autorizacao de recepcao, em ms
#define TENTATIVAS 5        // limite de tentativas para o mesmo pacote

// Tipos 0 a 3 seguem a troca dos exemplos. Os demais servem para o repasse.
#define DADOS 0            // leitura enviada pelo sensor ao gateway
#define ACK 1              // confirma somente o salto atual
#define RTS 2              // pedido para transmitir
#define CTS 3              // permissao para transmitir
#define REPASSE 4          // leitura encaminhada pelo gateway ao outro no
#define ENTREGUE 5         // outro no confirmou o repasse
#define NAO_ENTREGUE 6     // repasse esgotou as tentativas

// Pinos CE = D7 e CSN = D8. O endereco do radio e igual nas tres placas.
RF24 radio(7, 8);
uint64_t endereco = 0x3030303030LL;

// Pacote de 6 bytes: [0] origem, [1] destino, [2] tipo,
// [3] sequencia, [4] valor e [5] CRC. Cada campo ocupa um byte.
// Cada destino tem uma sequencia propria. A ultima recebida evita duplicatas.
byte proximaSeq[3] = {0, 0, 0};
byte ultimaSeq[3] = {255, 255, 255};
// Guarda um dado confirmado para o loop tratar depois, sem chamadas recursivas.
byte pendente[6];
bool temPendente = false;
unsigned long instantePendente = 0;
bool enviando = false;  // impede conceder CTS enquanto fazemos outro envio

// Reserva local: quem pode nos enviar o dado e qual sequencia foi autorizada.
byte autorizado = 255;  // 255 significa que ninguem esta autorizado
byte seqAutorizada = 0;
unsigned long inicioReserva = 0;

// Calcula o CRC dos cinco primeiros bytes para detectar alteracao no pacote.
// Mantem o algoritmo do projeto anterior, com inicio 0xA7 e polinomio 0x07.
byte crc8(byte *p) {
  byte crc = 0xA7;
  for (byte i = 0; i < 5; i++) {
    crc ^= p[i];  // combina o proximo byte com o resultado parcial
    // Processa os oito bits do byte, do mais alto para o mais baixo.
    for (byte bit = 0; bit < 8; bit++) {
      if (crc & 0x80) crc = (crc << 1) ^ 0x07;
      else crc = crc << 1;
    }
  }
  return crc;
}

// Mostra TX ou RX seguido dos seis bytes em hexadecimal no Monitor Serial.
void printPacote(const char *rotulo, byte *p) {
  Serial.print(rotulo);
  for (byte i = 0; i < 6; i++) {
    Serial.print(' ');
    if (p[i] < 16) Serial.print('0');
    Serial.print(p[i], HEX);
  }
  Serial.println();
}

// Libera a autorizacao vencida. Subtrair millis tambem funciona na sua volta.
bool reservaAtiva() {
  if (millis() - inicioReserva >= TEMPO_RESERVA) autorizado = 255;
  return autorizado != 255;
}

// Escuta antes do RTS. true significa que o canal parece livre.
bool carrierSense() {
  radio.stopListening();  // encerra a medicao anterior de energia
  radio.startListening(); // comeca uma nova escuta
  delayMicroseconds(200); // da tempo para o detector observar o canal
  return !radio.testCarrier();  // ocupado = false; aparentemente livre = true
}

// Envia um pacote pronto e volta imediatamente para o modo de recepcao.
// Esta funcao nao faz carrier sense; o RTS faz isso em esperaCanalLivre().
bool transmite(byte *p) {
  p[5] = crc8(p);  // preenche o ultimo byte antes de transmitir
  radio.stopListening();
  bool saiu = radio.write(p, 6);  // envio pelo radio; ainda nao e ACK do destino
  radio.startListening();
  printPacote("TX:", p);
  return saiu;
}

// Responde CTS ou ACK com a mesma sequencia do pacote recebido.
// Sao respostas da troca em andamento, por isso nao disputam o canal novamente.
void enviaControle(byte destino, byte tipo, byte seq) {
  byte p[6] = {MEU_ID, destino, tipo, seq, 0, 0};
  transmite(p);
}

// Le apenas um pacote. Retorna true somente se ele for valido e for para nos.
bool recebe(byte *p) {
  if (!radio.available()) return false;
  radio.read(p, 6);
  printPacote("RX:", p);
  // CRC errado: descarta sem enviar ACK, para o remetente tentar de novo.
  if (crc8(p) != p[5]) {
    Serial.println(F("CRC errado"));
    return false;
  }
  // Ignora enderecos desconhecidos, pacote para outro no e nosso proprio envio.
  if (p[0] > 2 || p[1] != MEU_ID || p[0] == MEU_ID) return false;
  if (p[2] > NAO_ENTREGUE || p[3] > 15) return false;
  return true;
}

// Parte receptora da troca: RTS recebe CTS; dado autorizado recebe ACK.
void atende(byte *p) {
  byte origem = p[0];
  byte tipo = p[2];
  byte seq = p[3];

  if (tipo == RTS) {
    // Nao aceita outro envio se estamos ocupados ou se a reserva e de outro no.
    if (p[4] != 0 || enviando || temPendente) return;
    if (reservaAtiva() && (autorizado != origem || seqAutorizada != seq)) return;
    // Guarda a permissao antes de responder ao remetente.
    autorizado = origem;
    seqAutorizada = seq;
    inicioReserva = millis();
    enviaControle(origem, CTS, seq);
  }

  // Leituras, repasses e avisos usam a mesma confirmacao por ACK.
  if (tipo == DADOS || tipo >= REPASSE) {
    if (!reservaAtiva() || autorizado != origem || seqAutorizada != seq) return;
    if (seq != ultimaSeq[origem]) {
      // So guarda e marca como novo se houver espaco para tratar depois.
      if (temPendente) return;
      memcpy(pendente, p, 6);
      instantePendente = millis();
      temPendente = true;
      ultimaSeq[origem] = seq;
    }
    // Repeticao recebe ACK, mas nao executa a aplicacao outra vez.
    enviaControle(origem, ACK, seq);
    autorizado = 255;  // esta troca terminou; libera a recepcao
  }
}

// Espera o controle do destino certo, com o tipo e a sequencia esperados.
// Enquanto espera, atende pacotes recebidos; nao fica parado em delay().
bool esperaResposta(byte destino, byte tipo, byte seq, unsigned long tempo) {
  unsigned long inicio = millis();
  byte p[6];
  while (millis() - inicio < tempo) {
    if (!recebe(p)) continue;
    // recebe() ja conferiu o CRC e o destino local. Controle tem valor zero.
    if (p[0] == destino && p[2] == tipo && p[3] == seq && p[4] == 0) return true;
    atende(p);
  }
  return false;
}

// Disputa o meio somente antes do RTS, com espera aleatoria se estiver ocupado.
bool esperaCanalLivre() {
  unsigned long inicio = millis();
  while (millis() - inicio < TIMEOUT) {
    // Esta e a chamada do carrier sense antes de enviar o RTS.
    if (!reservaAtiva() && carrierSense()) return true;
    Serial.println(F("Meio ocupado"));
    // Durante a espera, continua atendendo o radio.
    // 255 nao e um endereco valido: usa a espera so para atender e contar o tempo.
    esperaResposta(255, 255, 0, random(5, 21));
  }
  return false;
}

// Parte transmissora completa: canal livre -> RTS -> CTS -> dado -> ACK.
// Todas as tentativas abaixo repetem o mesmo pacote e a mesma sequencia.
bool enviaComAck(byte destino, byte tipo, byte valor) {
  byte seq = proximaSeq[destino];
  proximaSeq[destino] = (seq + 1) % 16;  // proximo envio; depois de 15 volta a 0
  byte pedido[6] = {MEU_ID, destino, RTS, seq, 0, 0};
  byte dado[6] = {MEU_ID, destino, tipo, seq, valor, 0};
  enviando = true;

  for (byte tentativa = 1; tentativa <= TENTATIVAS; tentativa++) {
    // 1. Escuta o canal. 2. Pede permissao com RTS.
    if (esperaCanalLivre() && transmite(pedido)) {
      // 3. Sem o CTS correspondente, nao manda o dado.
      if (esperaResposta(destino, CTS, seq, TIMEOUT)) {
        // 4. Manda o dado autorizado. 5. So confirma sucesso ao receber ACK.
        if (transmite(dado) && esperaResposta(destino, ACK, seq, TIMEOUT)) {
          enviando = false;
          Serial.println(F("ACK recebido"));
          return true;
        }
      }
    }
    // Sem CTS ou ACK, sorteia uma pausa antes de refazer a troca inteira.
    if (tentativa < TENTATIVAS) {
      Serial.println(F("Sem resposta; nova tentativa"));
      esperaResposta(255, 255, 0, random(5, 51));
    }
  }
  enviando = false;
  Serial.println(F("Falha no envio"));
  return false;
}

// Configuracao comum as tres placas. Canal, taxa e tamanho precisam coincidir.
void configuraRadio() {
  Serial.begin(115200);
  if (!radio.begin()) {
    Serial.println(F("Radio nao responde"));
    while (1) {}
  }
  radio.setPALevel(RF24_PA_LOW);  // potencia mantida da configuracao anterior
  radio.setChannel(CANAL);
  radio.setPayloadSize(6);  // cinco campos mais o CRC em software
  radio.setAutoAck(false);  // o nosso codigo envia o ACK
  radio.setCRCLength(RF24_CRC_DISABLED);  // o nosso codigo calcula e confere o CRC
  radio.setDataRate(RF24_250KBPS);
  radio.openWritingPipe(endereco);
  radio.openReadingPipe(1, endereco);  // endereco comum; byte 1 escolhe o destino
  radio.startListening();
  // Evita que os nos escolham sempre as mesmas pausas e sequencias iniciais.
  randomSeed(analogRead(A7) ^ micros());
  for (byte i = 0; i < 3; i++) proximaSeq[i] = random(16);
  Serial.print(F("Pronto. MEU_ID = "));
  Serial.println(MEU_ID);
}

// Ligacao do HC-SR04: TRIG = D3, ECHO = D2, VCC = 5V e GND comum.
#define GATEWAY 0
#define TRIG 3
#define ECHO 2

// 255 forca o envio da primeira leitura. Os tempos sao guardados em ms.
byte ultimaFaixa = 255;
unsigned long ultimaMedicao = 0;
unsigned long ultimoEnvio = 0;

// Dispara o ultrassom e converte o tempo de ida e volta em distancia.
byte leSensor() {
  digitalWrite(TRIG, LOW);
  delayMicroseconds(2);
  digitalWrite(TRIG, HIGH);
  delayMicroseconds(10);
  digitalWrite(TRIG, LOW);
  // Espera o eco por no maximo 30000 us (30 ms). Sem eco, retorna zero.
  unsigned long duracao = pulseIn(ECHO, HIGH, 30000);
  unsigned long mm = duracao * 343UL / 2000UL;  // velocidade do som e ida/volta
  if (mm < 20 || mm > 4000) return 0;  // fora da faixa do sensor
  return (mm + 10) / 20;  // passos de 2 cm; zero indica leitura invalida
}

// Atende a troca do radio e depois mostra o que o gateway enviou a aplicacao.
void processaRadio() {
  byte p[6];
  if (recebe(p)) atende(p);
  if (!temPendente) return;
  // Copia antes de liberar o espaco do pacote pendente.
  memcpy(p, pendente, 6);
  temPendente = false;
  if (p[0] != GATEWAY) return;
  if (p[2] == REPASSE) {
    Serial.print(F("Recebi do outro no via gateway: "));
    Serial.println(p[4]);
  }
  if (p[2] == ENTREGUE) Serial.println(F("Outro no confirmou o repasse"));
  if (p[2] == NAO_ENTREGUE) Serial.println(F("Gateway nao conseguiu repassar"));
}

// Executa uma vez ao ligar ou reiniciar a placa.
void setup() {
  configuraRadio();
  pinMode(TRIG, OUTPUT);
  pinMode(ECHO, INPUT);
  digitalWrite(TRIG, LOW);
}

// Repete: atende o radio, mede o sensor e envia quando precisa atualizar.
void loop() {
  processaRadio();
  // Nao inicia a medicao bloqueante no meio de uma troca autorizada.
  if (reservaAtiva() || temPendente) return;
  if (millis() - ultimaMedicao < 200) return;  // intervalo nominal entre leituras
  ultimaMedicao = millis();

  // O valor viaja em passos de 2 cm: 30 significa 60 cm; 35 significa 70 cm.
  byte valor = leSensor();
  // As faixas permitem avisar rapido quando alguem entra ou sai do feixe.
  byte faixa;
  if (valor == 0) faixa = 0;
  else if (valor <= 30) faixa = 1;
  else if (valor >= 35) faixa = 2;
  else faixa = 3;

  // Um RTS pode ter chegado enquanto pulseIn esperava o eco.
  processaRadio();
  if (reservaAtiva() || temPendente) return;
  // Tambem envia periodicamente: 3,7 s no no 1 e 4,4 s no no 2.
  if (faixa != ultimaFaixa || millis() - ultimoEnvio >= 3000 + MEU_ID * 700) {
    if (enviaComAck(GATEWAY, DADOS, valor)) {
      // So marca como enviado se o gateway confirmou. Falha deixa tentar de novo.
      ultimaFaixa = faixa;
      ultimoEnvio = millis();
    }
  }
}
