#ifndef RG_MENU_ENGLISH_H
#define RG_MENU_ENGLISH_H

#include <string.h>

/* Display strings from the Full CD menu. Internal page and gadget IDs stay in the loader. */
static const char *menu_english_label(const char *text)
{
    static const struct { const char *source, *english; } labels[] = {
        {"Jouer", "Play"}, {"jouer", "Resume"}, {"match amical", "Exhibition"},
        {"reseau", "Network"}, {"saison", "Season"}, {"Charger", "Load"},
        {"Sauver", "Save"}, {"Charger/Sauver", "Load/Save"}, {"Consulter", "View"},
        {"Nouvelle saison", "New season"}, {"Abandon", "Leave"}, {"abandon", "Leave"},
        {"Aide Rebond: OUI", "Bounce aid: On"}, {"Aide rebond : NON", "Bounce aid: Off"},
        {"AideRebond: NON", "Bounce aid: Off"}, {"Camera : Fixe", "Camera: Fixed"},
        {"Camera : fixe", "Camera: Fixed"}, {"Camera : Joueur 1", "Camera: Player 1"},
        {"Camera : Joueur 2", "Camera: Player 2"}, {"Camera : derriere J2", "Camera: Player 2"},
        {"Match : Double", "Match: Doubles"}, {"Match : Simple", "Match: Singles"},
        {"Type match : double", "Match: Doubles"}, {"Niveau : Amateur", "Level: Amateur"},
        {"Niveau : Debutant", "Level: Beginner"}, {"Niveau : Pro", "Level: Pro"},
        {"Sexe : Feminin", "Sex: Female"}, {"Sexe: Feminin", "Sex: Female"},
        {"Sexe: Masculin", "Sex: Male"}, {"0 joueur", "0 players"}, {"0 joueurs", "0 players"},
        {"1 joueur", "1 player"}, {"2 joueurs", "2 players"}, {"3 joueurs", "3 players"},
        {"4 joueurs", "4 players"}, {"Coup Droit", "Forehand"}, {"Revers", "Backhand"},
        {"Service", "Serve"}, {"Vitesse", "Speed"}, {"Volee", "Volley"},
        {"Definir Touches", "Set keys"}, {"Ambiance", "Music"}, {"Arbitre", "Umpire"},
        {"Balles", "Effects"}, {"General", "Master"}, {"Public", "Crowd"},
        {"Debutant", "Beginner"}, {"Niveau :", "Level:"}, {"Nom :", "Name:"},
        {"Nom", "Name"}, {"Nom:", "Name:"}, {"Dotation", "Prize money"},
        {"Primes", "Prizes"}, {"Tour atteint", "Round reached"}, {"Vainqueur", "Winner"},
        {"TOURNOI", "TOURNAMENT"}, {"Tournoi", "Tournament"}, {"Tour", "Round"},
        {"Type du terrain", "Surface"}, {"Type terrain", "Surface"}, {"Categorie", "Category"},
        {"Tetes de series", "Seeds"}, {"Adversaire :", "Opponent:"}, {"Classement", "Rankings"},
        {"Resultats des tournois", "Tournament results"}, {"Resulats Tournois", "Tournament results"},
        {"Terminer", "Finish"}, {"Gains:", "Earnings:"}, {"Points bonus:", "Bonus points:"},
        {"Points tournois:", "Tournament points:"}, {"Rang :", "Rank:"},
        {"Inscriptions", "Tournament entry"}, {"Vous pouvez vous inscrire", "You can enter"},
        {"jusqu'a 10 tournois.", "up to 10 tournaments."},
        {"La fenetre en bas gauche de", "The lower-left panel"},
        {"l'ecran vous indique", "lists the seeded players"},
        {"quelles sont les tetes de", "already entered in"},
        {"serie deja inscrites au", "the selected"},
        {"tournoi selectionne.", "tournament."},
        {"Les tournois du Grand Chelem", "Grand Slam tournaments"},
        {"sont en rouge,", "are red,"}, {"les tournois majeurs en jaune", "major tournaments are yellow"},
        {"et les tournois normaux en", "and regular tournaments"},
        {"blanc.", "are white."}, {"Creer partie", "Host match"}, {"Joindre partie", "Join match"},
        {"Reseau", "Network"}, {"ATTENTE...", "WAITING..."}, {"BRAVO !!!", "WELL DONE!"},
        {"Avant :", "Up:"}, {"Arriere :", "Down:"}, {"Droite :", "Right:"}, {"Gauche :", "Left:"},
        {"CLAVIER 1", "KEYBOARD 1"}, {"CLAVIER 2", "KEYBOARD 2"}, {"cv", ""},
        {"1/16 de finale", "Round of 32"}, {"1/8 de finale", "Round of 16"},
        {"1/4 de finale", "Quarterfinal"}, {"1/2 finale", "Semifinal"}, {"Finale", "Final"},
        {"Afrique du Sud", "South Africa"}, {"Allemagne", "Germany"}, {"Angleterre", "England"},
        {"Australie", "Australia"}, {"Bresil", "Brazil"}, {"Chine", "China"},
        {"Espagne", "Spain"}, {"Etats-Unis", "United States"}, {"Etats-Unis (Ouest)", "USA (West)"},
        {"Hollande", "Netherlands"}, {"Inde", "India"}, {"Italie", "Italy"},
        {"Japon", "Japan"}, {"Russie", "Russia"}, {"Suede", "Sweden"},
        {"ASSISTANT PRODUCTION", "PRODUCTION ASSISTANT"},
        {"CHEF DE PROJET MICROFOLIE'S", "MICROFOLIE'S PROJECT LEAD"},
        {"DESIGN GRAPHIQUE", "GRAPHIC DESIGN"}, {"DEVELOPPEMENT", "DEVELOPMENT"},
        {"GRAPHISME MENUS", "MENU ART"}, {"INFOGRAPHISTES", "GRAPHIC ARTISTS"},
        {"JOUEURS - CAPTURE MOUVEMENT", "PLAYERS - MOTION CAPTURE"},
        {"MUSIQUE & SONS", "MUSIC & SOUND"}, {"PROGRAMMATION", "PROGRAMMING"},
        {"REALISATION", "DIRECTION"},
    };
    for (size_t i = 0; i < sizeof(labels) / sizeof(labels[0]); ++i) {
        if (strcmp(text, labels[i].source) == 0) return labels[i].english;
    }
    return text;
}
#endif
