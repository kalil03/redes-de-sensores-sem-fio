# Protocolo desta branch

Cada placa tem um unico sketch: `no1/no1.ino`, `no2/no2.ino` e
`gateway/gateway.ino`. Configuracao, envio, recepcao e aplicacao estao nesses
arquivos. O gateway tem ID 0; os sensores tem ID 1 e 2.

## Relacao com os exemplos da aula

Os exemplos b e receptor em https://dontpad.com/opt101 usam RTS, CTS, dado
(MSG) e ACK. Esta branch segue essa troca de quatro etapas e acrescenta a
escuta testCarrier() mostrada no exemplo envia. Mantem o CRC em software
que ja existia no projeto.

Isso e uma versao didatica, nao uma implementacao completa do MACAW original.
O artigo original inclui tambem DS, RRTS e regras de backoff compartilhado:
https://pdos.csail.mit.edu/archive/decouto/papers/bharghavan94.pdf
Essas etapas adicionais nao aparecem nos exemplos consultados da aula.

## Pacote

| Byte | Conteudo |
|---|---|
| 0 | Origem: 0, 1 ou 2 |
| 1 | Destino: 0, 1 ou 2 |
| 2 | Tipo |
| 3 | Sequencia: 0 a 15 |
| 4 | Valor do sensor; zero nos controles |
| 5 | CRC-8 dos cinco primeiros bytes |

Os campos sao diretos, sem juntar origem/destino nem tipo/sequencia no
mesmo byte. O CRC usa polinomio 0x07 e inicio 0xA7, como antes. AutoAck e
CRC do radio continuam desligados. O pacote tem seis bytes fixos.

| Tipo | Valor | Uso |
|---|---|---|
| DADOS | 0 | Sensor envia ao gateway |
| ACK | 1 | Confirma o dado de um salto |
| RTS | 2 | Pede autorizacao para enviar |
| CTS | 3 | Autoriza o envio |
| REPASSE | 4 | Gateway envia ao outro sensor |
| ENTREGUE | 5 | Gateway avisa que o outro sensor confirmou |
| NAO_ENTREGUE | 6 | Gateway avisa que nao conseguiu o repasse |

## Onde esta cada passo

`loop()` dos nos le o sensor e chama `enviaComAck(0, DADOS, valor)`.
`enviaComAck()` faz a mesma troca para DADOS, REPASSE e avisos de entrega:

```text
esperaCanalLivre -> RTS -> espera CTS -> dado -> espera ACK
```

`esperaCanalLivre()` chama `carrierSense()`: reinicia a escuta, espera 200 us
e consulta `radio.testCarrier()`. Esse detector indica energia acima do
limiar do radio. Nao mede todo ruido possivel. Se ocupado, espera de 5 a
20 ms atendendo o radio, ate o limite de 100 ms por tentativa.

`recebe()` confere CRC, enderecos, tipo e sequencia. `atende()` responde ao
RTS com CTS e guarda uma autorizacao local por ate 300 ms. So aceita o dado
com a origem e a sequencia autorizadas. O ACK encerra essa autorizacao.
CTS e ACK respondem diretamente, sem disputar o canal de novo.

Cada tentativa espera ate 100 ms por CTS e por ACK. Sem CTS, nao transmite
o dado. Sao ate cinco tentativas, com espera aleatoria de 5 a 50 ms entre
elas. Todas repetem o mesmo dado e a mesma sequencia. Duplicata recebe ACK,
mas nao e entregue de novo a aplicacao. A sequencia so avanca para o proximo
envio ao mesmo destino. Uma volta de sequencia ou um reset ainda pode
confundir mensagens antigas.

A reserva e local: nao ha NAV para quem escuta uma conversa de terceiros.
Um receptor transmitindo ou com um dado pendente nao concede outro RTS.
Isso simplifica a versao inicial, mas nao garante ausencia de colisoes.

## Repasse e painel

```text
no 1 -> gateway: DADOS
gateway -> no 2: REPASSE
gateway -> no 1: ENTREGUE ou NAO_ENTREGUE
```

No sentido contrario, trocam-se os nos 1 e 2. Cada seta usa RTS/CTS/dado/ACK.
ACK confirma um salto. ENTREGUE depende do ACK do outro no. O proprio aviso
de entrega tambem pode falhar; o resultado e mostrado na serial.

O gateway mantem o formato serial `APP` para o servidor existente e registra
em `t_ms` o instante em que recebeu o dado. O painel conta passagens pelo
recebimento das leituras; um pacote perdido ainda pode perder uma passagem.

## Sensor e configuracao

Canal 103, 250 kbps, PA_LOW, CE=D7, CSN=D8 e endereco 0x3030303030 nas tres
placas. Alterar canal nas tres quando o professor pedir.

HC-SR04: TRIG=D3, ECHO=D2. `leSensor()` usa `pulseIn()` com timeout de 30 ms.
Nao inicia essa medicao durante uma troca que ja recebeu autorizacao.
O radio pode aguardar ate 30 ms se um RTS chegar durante a medicao.

Valor 1..200 representa passos de 2 cm. Zero indica leitura invalida.
Mede nominalmente a cada 200 ms, envia na mudanca de faixa (ate 60 cm,
intermediaria, a partir de 70 cm ou invalida) e atualiza a cada 3,7 s/no 1
ou 4,4 s/no 2. Se falhar o envio, tenta a leitura atual no proximo ciclo.
As esperas de radio atrasam as medicoes. Esta versao prioriza leitura do
codigo e deve ser medida na bancada antes de qualquer ajuste de desempenho.

## Conferir na bancada

Regravar as tres placas: esta versao nao conversa com o pacote anterior.
Testar primeiro sem ruido, depois com interferencia fraca. Conferir tambem:
destino desligado, perda de CTS (nenhum dado enviado), perda de ACK (dado
repetido sem processar duas vezes) e pacote com CRC errado (sem ACK).

Os logs `TX:` e `RX:` mostram os seis bytes em hexadecimal.
`scripts/valida_handshake.py` confere RTS/CTS/dado/ACK nesse formato.
O validador de logs nao substitui teste fisico nem executa o firmware.
