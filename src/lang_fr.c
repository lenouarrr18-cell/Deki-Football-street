/* Textes francais (langue par defaut, §10.3). */
#include "lang.h"

static const char *const fr[S_COUNT] = {
    [S_EXHIBITION] = "Match exhibition", [S_TEAM_CAREER] = "Carrière équipe", [S_PLAYER_CAREER] = "Carrière joueur",
    [S_TUTORIAL] = "Tutoriel", [S_EDITOR] = "Éditeur de clubs", [S_OPTIONS] = "Options", [S_CONTROLS] = "Commandes",
    [S_CREDITS] = "Crédits",
    [S_HELP_MENU] = "X : valider   Haut/Bas : choisir", [S_HELP_SETTINGS] = "Gauche/Droite : modifier   Rond : retour",
    [S_BACK] = "Retour", [S_START_MATCH] = "LANCER LE MATCH",
    [S_HOME] = "Domicile", [S_AWAY] = "Extérieur", [S_FORMAT] = "Format", [S_GOALS] = "Buts", [S_SURFACE] = "Terrain",
    [S_DURATION] = "Durée", [S_DIFFICULTY] = "Difficulté", [S_BOUNDS] = "Limites", [S_FOULS] = "Fautes",
    [S_GOALS_HANDBALL] = "Handball, avec gardien", [S_GOALS_SMALL] = "Petit poteau, sans gardien",
    [S_SURF_CONCRETE] = "Béton de quartier", [S_SURF_DIRT] = "Terre battue", [S_SURF_SYNTH] = "Synthétique",
    [S_SURF_URBAN] = "Urbain aménagé",
    [S_EASY] = "Facile", [S_NORMAL] = "Normal", [S_HARD] = "Difficile", [S_LEGEND] = "Légende",
    [S_WALLS] = "Murets (jeu continu)", [S_OUTS] = "Sorties et remises en jeu", [S_YES] = "Oui", [S_NO] = "Non",
    [S_GENERIC_TEAM] = "Équipe de rue",
    [S_VOL_MASTER] = "Volume général", [S_VOL_MUSIC] = "Musique", [S_VOL_SFX] = "Effets sonores",
    [S_SHOW_FPS] = "Afficher les fps", [S_CAM_DISTANCE] = "Caméra : distance", [S_CAM_HEIGHT] = "Caméra : hauteur",
    [S_CAM_SPEED] = "Caméra : réactivité", [S_PRESET] = "Commandes",
    [S_PAUSE] = "PAUSE", [S_RESUME] = "Reprendre", [S_RESTART] = "Recommencer", [S_SUBSTITUTIONS] = "Remplacements",
    [S_QUIT] = "Quitter au menu", [S_QUIT_FORFEIT] = "Abandonner (défaite 0-3)",
    [S_WIN] = "VICTOIRE !", [S_LOSS] = "DÉFAITE", [S_DRAW] = "MATCH NUL", [S_REPLAY] = "Rejouer",
    [S_MAIN_MENU] = "Menu principal", [S_CONTINUE] = "Continuer", [S_MAN_OF_MATCH] = "Homme du match",
    [S_GOAL] = "BUT !", [S_GOLDEN_GOAL] = "BUT EN OR", [S_THROWIN] = "Touche", [S_CORNER] = "Corner",
    [S_GOALKICK] = "Renvoi", [S_FREEKICK] = "Coup franc", [S_PENALTY] = "Penalty !", [S_FOUL] = "Faute",
    [S_CONTINUE_CAREER] = "Continuer la carrière", [S_NEW_CAREER] = "Nouvelle carrière",
    [S_PICK_CLUB] = "CHOISIR UN CLUB", [S_CREATE_AVATAR] = "CRÉER SON JOUEUR",
    [S_PLAY_MATCH] = "Jouer le match", [S_NEXT_COMPETITION] = "Compétition suivante", [S_TABLE] = "Classement",
    [S_SQUAD] = "Effectif", [S_MARKET] = "Recrutement", [S_TRAINING] = "Entraînement",
    [S_PROGRESSION] = "Progression", [S_SAVE_QUIT] = "Sauvegarder et quitter",
    [S_CHAMPION] = "CHAMPION !", [S_QUALIFIED] = "QUALIFIÉ pour le niveau supérieur",
    [S_ELIMINATED] = "Éliminé", [S_FINISHED] = "Compétition terminée",
    [S_SAVE_ERROR] = "Sauvegarde impossible (carte mémoire pleine ?)",
    [S_SAVE_INVALID] = "Sauvegarde invalide : valeurs par défaut", [S_SAVED] = "Sauvegardé",
    [S_CREATE_CLUB] = "Créer un club", [S_SAVE] = "Enregistrer", [S_DELETE] = "Supprimer", [S_CANCEL] = "Annuler",
    [S_VALIDATE] = "Valider",
};

static const char *const *table = fr;

void lang_set(int lang)
{
    (void)lang;   /* une seule langue pour l'instant */
    table = fr;
}

const char *tr(StrId id)
{
    if ((unsigned)id >= S_COUNT || !table[id]) return "?";
    return table[id];
}
