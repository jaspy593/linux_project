import random
import networkx as nx
import matplotlib.pyplot as plt


# Génération graphe aléatoire
def generation_aleatoire(n, p):
    G = {}

    for i in range(n):
        G[i] = []

    for i in range(n):
        for j in range(i + 1, n):
            if random.random() < p:
                G[i].append(j)
                G[j].append(i)

    return G


# DFS
def dfs(G, sommet, visites):
    visites.add(sommet)

    for voisin in G[sommet]:
        if voisin not in visites:
            dfs(G, voisin, visites)


# Test connexité
def est_connexe(G):
    if len(G) == 0:
        return True

    visites = set()

    depart = next(iter(G))

    dfs(G, depart, visites)

    return len(visites) == len(G)


# Suppression multi-arêtes
def supprimer_multi_aretes(G):
    for sommet in G:
        G[sommet] = list(set(G[sommet]))

    return G


# Suppression boucles
def supprimer_boucles(G):
    for sommet in G:
        G[sommet] = [v for v in G[sommet] if v != sommet]

    return G


# Conversion dictionnaire -> NetworkX
def vers_networkx(G):
    G_nx = nx.Graph()

    for sommet in G:
        G_nx.add_node(sommet)

    for sommet in G:
        for voisin in G[sommet]:
            G_nx.add_edge(sommet, voisin)

    return G_nx


# Clique maximum
def est_clique(G):
    """
    Retourne la clique maximum du graphe G (NetworkX)
    """

    max_clique = []

    def bron_kerbosch(R, P, X):
        nonlocal max_clique

        if not P and not X:
            if len(R) > len(max_clique):
                max_clique = list(R)
            return

        for v in list(P):
            bron_kerbosch(
                R | {v},
                P & set(G.neighbors(v)),
                X & set(G.neighbors(v))
            )

            P.remove(v)
            X.add(v)

    bron_kerbosch(
        set(),
        set(G.nodes()),
        set()
    )

    return max_clique


# Affichage du graphe
def afficher_graphe(G_nx, clique=None):

    pos = nx.spring_layout(G_nx)

    couleurs = []

    for sommet in G_nx.nodes():
        if clique and sommet in clique:
            couleurs.append("red")
        else:
            couleurs.append("lightblue")

    nx.draw(
        G_nx,
        pos,
        with_labels=True,
        node_color=couleurs,
        node_size=700
    )

    plt.show()

