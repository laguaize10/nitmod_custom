#ifndef CCXAC_ANTITAMPER_H
#define CCXAC_ANTITAMPER_H

namespace ccxac {

/* Contrôles d'intégrité du rendu, rapportés uniquement au serveur de jeu. */
class AntiTamper {
public:
    static void init();
    static void shutdown();
    static void check();
    static void observeRenderSubmission(int before, int after);
    static void observePlayerHead(int before, int after);

private:
    static void reportTamper(const char* details);
};

} /* namespace ccxac */

#endif /* CCXAC_ANTITAMPER_H */
