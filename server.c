/*/*
    Le serveur realise d'abord ses propres tirages pseudo-aléatoires pour construire un histogramme local.
    Il se met ensuite en écoute et recoit l'histogramme du client via une socket TCP.
    Les données du client sont ensuite fusionnées avec celles du serveur, permettant de calculer
    un histogramme global et d'obtenir des statistiques précises sur l'uniformité des nombres générés.
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <math.h>
#include <time.h>

#define NB_INTERVALLES 1000
#define PORT 12346
#define NB_CLIENTS 1
#define NB_TIRAGES_SERVEUR 1000000000LL  // 1 milliard côté serveur

long long tableau_serveur[NB_INTERVALLES] = {0};

int main() {
    printf("=== Serveur : Début des tirages aléatoires ===\n");
    printf("=== Le serveur va effectuer %lld tirages ===\n", NB_TIRAGES_SERVEUR);
    
    // Initialisation du générateur aléatoire
    srand((unsigned)(time(NULL) ^ getpid()));
    
    // Le serveur effectue ses propres tirages
    for (long long t = 0; t < NB_TIRAGES_SERVEUR; t++) {
        double v = (double)rand() / ((double)RAND_MAX + 1.0);
        int ind = (int)(v * NB_INTERVALLES);
        if (ind < 0) ind = 0;
        if (ind >= NB_INTERVALLES) ind = NB_INTERVALLES - 1;
        tableau_serveur[ind]++;
    }
    
    printf("=== Tirages du serveur terminés ===\n");
  
    
    printf("\n=== Serveur en écoute sur le port %d ===\n", PORT);
    int sockfd = socket(AF_INET, SOCK_STREAM, 0);
    if (sockfd < 0) { perror("socket"); exit(1); }
    
    struct sockaddr_in serv_addr = {0};
    serv_addr.sin_family = AF_INET;
    serv_addr.sin_port = htons(PORT);
    serv_addr.sin_addr.s_addr = INADDR_ANY;
    
    if (bind(sockfd, (struct sockaddr*)&serv_addr, sizeof(serv_addr)) < 0) { 
        perror("bind"); exit(1); 
    }
    if (listen(sockfd, NB_CLIENTS) < 0) { 
        perror("listen"); exit(1); 
    }
    
    int clientfd = accept(sockfd, NULL, NULL);
    if (clientfd < 0) { perror("accept"); exit(1); }
    printf("=== Client connecté (fd: %d) ===\n", clientfd);
    
    long long client_hist[NB_INTERVALLES];
    if (read(clientfd, client_hist, sizeof(client_hist)) != sizeof(client_hist)) { 
        perror("read"); exit(1); 
    }
    close(clientfd);
    close(sockfd);
    
    // Affichage des 10 premières valeurs reçues
    printf("\n=== Données reçues du client (fd: %d) ===\n", clientfd);
    for (int j = 0; j < 10; j++) 
        printf("Indice %d : %lld\n", j, client_hist[j]);
    
    // Ajout au tableau serveur (fusion des histogrammes)
    for (int i = 0; i < NB_INTERVALLES; i++)
        tableau_serveur[i] += client_hist[i];
    
    // Statistiques
    long long max = tableau_serveur[0], min = tableau_serveur[0];
    double somme = 0.0, somme2 = 0.0;
    long long total = 0;
    
    for (int i = 0; i < NB_INTERVALLES; i++) {
        total += tableau_serveur[i];
        double mid = (i + 0.5)/NB_INTERVALLES;
        somme += mid * tableau_serveur[i];
        somme2 += mid*mid * tableau_serveur[i];
        if (tableau_serveur[i] > max) max = tableau_serveur[i];
        if (tableau_serveur[i] < min) min = tableau_serveur[i];
    }
    
    double moy = somme / total;
    double var = somme2 / total - moy*moy;
    double diff = 100.0 * (double)(max - min) / (double)max;
    
    // Affichage 10 premières et 10 dernières valeurs
    printf("\n=== Tableau serveur apres msj (10 premeères valeurs) ===\n");
    for (int i = 0; i < 10; i++) 
        printf("Indice %d : %lld\n", i, tableau_serveur[i]);
    
    printf("\n=== Tableau serveur apres msj (10 dernieres valeurs) ===\n");
    for (int i = NB_INTERVALLES-10; i < NB_INTERVALLES; i++) 
        printf("Indice %d : %lld\n", i, tableau_serveur[i]);
    
    // Affichage statistiques
    printf("\n=== STATISTIQUES FINALES (Total: %lld tirages) ===\n", total);
    printf("Moyenne globale : %.8lf\n", moy);
    printf("Variance globale : %.8lf\n", var);
    printf("Max : %lld, Min : %lld, Diff : %.4f%%\n", max, min, diff);
    
   // Calcul du pourcentage d'intervalles avec écart > 5%
double freq_attendue = (double)total / NB_INTERVALLES;
int nb_depassant_5 = 0;
for (int i = 0; i < NB_INTERVALLES; i++) {
    double erreur = fabs(tableau_serveur[i] - freq_attendue) / freq_attendue * 100.0;
    if (erreur > 5.0) nb_depassant_5++;
}
double pourcentage_ecart = (double)nb_depassant_5 / NB_INTERVALLES * 100.0;
printf("\nPourcentage d'intervalles avec écart > 5%% : %.2f%%\n", pourcentage_ecart);

    
    printf("\n=== Serveur terminé ===\n");
    return 0;
}