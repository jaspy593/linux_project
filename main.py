from graphe2 import *

n = 30
p = 0.3

G = generation_aleatoire(n, p)
print("Creation de graphe en cours")
while not est_connexe(G):
    G = generation_aleatoire(n, p)
      
G = supprimer_multi_aretes(G)
G = supprimer_boucles(G)

print("Graphe :")
print(G)

# Conversion vers NetworkX
G_nx = vers_networkx(G)

# Recherche clique maximum
clique_max = est_clique(G_nx)

print("\nClique maximum :", clique_max)
print("Taille :", len(clique_max))
print("Les clique en rouge est le communoter")

# Affichage
afficher_graphe(G_nx, clique_max)