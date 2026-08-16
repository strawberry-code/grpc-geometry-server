"""Collega spostamento punto

Si esegue con:  atlas exec .atlas/scripts/002-collega-spostamento-punto.py

Lo script gira dentro una sola transazione: se qualcosa non torna, il grafo resta
com'era. Alla chiusura la forma viene validata (id unici, archi risolti, niente cicli).
"""
from core import mutate


def run(g):
    mutate.link(g, "F13", blocked_by="C06")
