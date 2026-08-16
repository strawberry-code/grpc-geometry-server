"""Riapre e08 credenziali mancanti

Si esegue con:  atlas exec .atlas/scripts/003-riapre-e08-credenziali-mancanti.py

Lo script gira dentro una sola transazione: se qualcosa non torna, il grafo resta
com'era. Alla chiusura la forma viene validata (id unici, archi risolti, niente cicli).
"""
from core import mutate


def run(g):
    mutate.reopen(g, "E08")
