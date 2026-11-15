#ifndef CCXAC_MODULES_H
#define CCXAC_MODULES_H

namespace ccxac {

/* Découvre les modules chargés ; le hachage est différé aux frames rendues. */
void scanAndSendModules();

/* Hache au plus 256 Kio par frame, en rendant la main après 4 ms. */
void processModuleScan();

/* Réinitialise les rapports en attente (réinit client ou CCxAC désactivé). */
void clearModuleQueue();

/* Envoie au plus un rapport prêt par frame. */
bool processModuleQueue();

} /* namespace ccxac */

#endif /* CCXAC_MODULES_H */
