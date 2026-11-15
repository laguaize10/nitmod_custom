#ifndef CCXAC_MEMORY_H
#define CCXAC_MEMORY_H

namespace ccxac {

/* Inspection incrémentale du processus de jeu courant. */
void processMemoryScan();
void clearMemoryScan();

/* File d'attente d'un état ou d'une détection, via le budget binaire partagé. */
bool processMemoryQueue();
/* Les détections confirmées passent avant les captures et les états. */
bool processMemoryHitQueue();

} /* namespace ccxac */

#endif /* CCXAC_MEMORY_H */
