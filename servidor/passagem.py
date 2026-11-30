class Detector:
    """Um detector por conexao com o gateway. Tempo em ms do proprio gateway."""

    def __init__(self):
        self.reinicia()

    def reinicia(self):
        self.perto = {1: None, 2: None}
        self.visto = {}
        self.primeiro = None
        self.inicio = 0
        self.armado = False

    def recebe(self, leitura):
        no = leitura['no']
        tempo = leitura['gateway_ms']
        distancia = leitura['distancia_mm']

        if self.visto and (tempo < max(self.visto.values()) or
                           tempo - min(self.visto.values()) > 15000):
            self.reinicia()

        self.visto[no] = tempo
        antes = self.perto[no]
        if distancia is None:
            self.perto[no] = None
            self.armado = False
            self.primeiro = None
            return
        if distancia <= 600:
            self.perto[no] = True
        elif distancia >= 700:
            self.perto[no] = False

        if self.primeiro and tempo - self.inicio > 4000:
            self.primeiro = None
            self.armado = False

        if all(p is False for p in self.perto.values()):
            self.armado = True

        if not self.armado or antes is not False or self.perto[no] is not True:
            return
        if self.primeiro is None or self.primeiro == no:
            self.primeiro = no
            self.inicio = tempo
            return

        primeiro = self.primeiro
        self.primeiro = None
        self.armado = False
        if tempo - self.inicio >= 150:
            return 'entrada' if primeiro == 1 else 'saida'
