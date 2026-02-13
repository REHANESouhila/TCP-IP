
/*/*
    Le client génère un tres grand nombre de nombres pseudo-aleatoires en parallèle
    via plusieurs processus enfants. Chaque processus met a jour son propre histogramme
    stocké dans une mémoire partagée (mmap), accessible à tous les fils créés par fork().
    Le parent fusionne ensuite ces histogrammes locaux dans un tableau global,
    puis envoie les résultats au serveur via une socket TCP pour analyse finale.
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/mman.h>
#include <semaphore.h>
#include <fcntl.h>      
#include <arpa/inet.h>
#include <time.h>
#include <sys/wait.h>

#define NB_PROCESSUS 8
#define NB_INTERVALLES 1000
#define NB_TIRAGES 1000000000LL   //  1 milliard 
#define PORT 12346
#define SERVER_IP "127.0.0.1"

// Structure pour stocker les histogrammes locaux de chaque processus
typedef struct {
    long long histogramme_locaux[NB_INTERVALLES];
} ResultatProcessus;

long long *tableau_partage;      
sem_t *mutex_partage;            

// Fonction exécutée par chaque processus enfant
void travail_processus(int id, long long tirages_par_processus, ResultatProcessus *Resultat) {
    srand((unsigned)(time(NULL) ^ (getpid()<<16))); // initialisation du générateur
    for (long long t = 0; t < tirages_par_processus; t++) {
        double v = (double)rand() / ((double)RAND_MAX + 1.0);
        int ind = (int)(v * NB_INTERVALLES);
        if (ind < 0) ind = 0;
        if (ind >= NB_INTERVALLES) ind = NB_INTERVALLES - 1;
        Resultat[id].histogramme_locaux[ind]++;
    }
    printf("[Processus %d] Mise à jour du tableau partagé terminée.\n", id);
    _exit(0);
}

int main() {
    printf("=== Initialisation de la mémoire partagée (CLIENT) ===\n");
    printf("=== Le client va effectuer %lld tirages ===\n", NB_TIRAGES);
    
    ResultatProcessus *Resultat = mmap(NULL, NB_PROCESSUS * sizeof(ResultatProcessus),
                                       PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    if (Resultat == MAP_FAILED) { perror("mmap"); exit(1); }

    memset(Resultat, 0, NB_PROCESSUS * sizeof(ResultatProcessus));

    printf("=== Création du sémaphore ===\n");
    sem_unlink("/mutex_partage");
    mutex_partage = sem_open("/mutex_partage", O_CREAT | O_EXCL, 0644, 1);
    if (mutex_partage == SEM_FAILED) { perror("sem_open"); exit(1); }

    printf("=== Lancement des processus enfants ===\n");
    long long tirages_par_processus = NB_TIRAGES / NB_PROCESSUS;
    for (int i = 0; i < NB_PROCESSUS; i++) {
        pid_t pid = fork();
        if (pid < 0) { perror("fork"); exit(1); }
        if (pid == 0) travail_processus(i, tirages_par_processus, Resultat);
    }

    printf("=== Attente de la fin des processus enfants ===\n");
    for (int i = 0; i < NB_PROCESSUS; i++) wait(NULL);

    // Création du tableau partagé global
    tableau_partage = mmap(NULL, NB_INTERVALLES * sizeof(long long),
                           PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    if (tableau_partage == MAP_FAILED) { perror("mmap global"); exit(1); }

    // Fusion des histogrammes locaux dans le tableau global
    for (int j = 0; j < NB_INTERVALLES; j++) {
        tableau_partage[j] = 0;
        for (int i = 0; i < NB_PROCESSUS; i++)
            tableau_partage[j] += Resultat[i].histogramme_locaux[j];
    }

    // Connexion au serveur
    printf("\n=== Connexion au serveur ===\n");
    int sock_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (sock_fd < 0) { perror("socket"); exit(1); }

    struct sockaddr_in serv_addr = {0};
    serv_addr.sin_family = AF_INET;
    serv_addr.sin_port = htons(PORT);
    inet_pton(AF_INET, SERVER_IP, &serv_addr.sin_addr);

    if (connect(sock_fd, (struct sockaddr*)&serv_addr, sizeof(serv_addr)) < 0) {
        perror("connect"); exit(1);
    }
    printf("=== Connexion réussie au serveur (socket fd : %d) ===\n", sock_fd);

    // Envoi des données
    printf("\n=== Envoi des données au serveur ===\n");
    size_t total_envoye = 0;
    while (total_envoye < NB_INTERVALLES * sizeof(long long)) {
        ssize_t envoye = send(sock_fd, ((char *)tableau_partage) + total_envoye,
                              NB_INTERVALLES * sizeof(long long) - total_envoye, 0);
        if (envoye <= 0) { perror("send"); exit(1); }
        total_envoye += envoye;
    }
    printf("=== Données envoyées avec succès ===\n");

    close(sock_fd);
    munmap(Resultat, NB_PROCESSUS * sizeof(ResultatProcessus));
    munmap(tableau_partage, NB_INTERVALLES * sizeof(long long));
    sem_close(mutex_partage);
    sem_unlink("/mutex_partage");

    printf("=== Client terminé ===\n");
    return 0;
}