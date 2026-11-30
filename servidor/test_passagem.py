import unittest

from servidor.app import create_app, grava, interpreta
from servidor.passagem import Detector
from servidor.test_app import evento
from tempfile import TemporaryDirectory
from pathlib import Path


class PassagemTest(unittest.TestCase):
    def test_sequencias(self):
        # fundo livre antes de cada ensaio
        casos = [
            ([(1, 30, 200), (1, 30, 400), (2, 30, 700), (2, 30, 900)], ['entrada']),
            ([(2, 30, 200), (2, 90, 400), (1, 30, 900)], ['saida']),
            ([(1, 30, 200), (2, 30, 4300)], []),
            ([(1, 30, 200), (1, 0, 400), (2, 30, 900)], []),
            ([(1, 30, 200), (2, 30, 270)], []),
            ([(1, 30, 200), (2, 30, 5)], []),
            ([(1, 30, 200), (2, 30, 700), (2, 90, 900), (1, 90, 1100),
              (2, 30, 1300), (1, 30, 1600)], ['entrada', 'saida']),
        ]
        for amostras, esperado in casos:
            with self.subTest(amostras=amostras):
                d = Detector()
                sentidos = []
                for no, cm, ms in [(1, 90, 0), (2, 90, 10)] + amostras:
                    sentido = d.recebe(dict(no=no, distancia_mm=cm*10 or None, gateway_ms=ms))
                    if sentido:
                        sentidos.append(sentido)
                self.assertEqual(sentidos, esperado)

    def test_totais_persistem(self):
        with TemporaryDirectory() as pasta:
            db = Path(pasta) / 'teste.sqlite3'
            create_app(db)
            d = Detector()
            for no, valor, ms in [(1, 50, 1), (2, 50, 2), (1, 20, 500), (2, 20, 1200)]:
                grava(db, interpreta(evento(no=no, valor=valor, t_ms=ms)), d)
            r = create_app(db).test_client().get('/api/status').get_json()
            self.assertEqual(r['totais'], dict(entrada=1, saida=0))
            self.assertEqual([p['sentido'] for p in r['passagens']], ['entrada'])
