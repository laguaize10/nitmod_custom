#ifndef CCXAC_OPENGL_H
#define CCXAC_OPENGL_H

/*
 * Chargement direct des fonctions OpenGL pour la capture d'écran.
 * Contourne les syscalls du moteur et appelle OpenGL directement.
 */

#ifdef _WIN32
    #define CCXAC_GL_CALL __stdcall
#else
    #define CCXAC_GL_CALL
#endif

namespace ccxac {
namespace OpenGL {

#define CCXAC_GL_FRONT               0x0404
#define CCXAC_GL_BACK                0x0405
#define CCXAC_GL_RGB                 0x1907
#define CCXAC_GL_RGBA                0x1908
#define CCXAC_GL_UNSIGNED_BYTE       0x1401
#define CCXAC_GL_PACK_ALIGNMENT      0x0D05
#define CCXAC_GL_FRAMEBUFFER         0x8D40
#define CCXAC_GL_NO_ERROR            0

typedef void (CCXAC_GL_CALL *glReadPixels_t)(int x, int y, int width, int height, unsigned int format, unsigned int type, void *pixels);
typedef void (CCXAC_GL_CALL *glReadBuffer_t)(unsigned int mode);
typedef void (CCXAC_GL_CALL *glPixelStorei_t)(unsigned int pname, int param);
typedef unsigned int (CCXAC_GL_CALL *glGetError_t)(void);
typedef void (CCXAC_GL_CALL *glBindFramebuffer_t)(unsigned int target, unsigned int framebuffer);

/* Charge les pointeurs de fonctions OpenGL. */
bool init();
/* Décharge les pointeurs (ferme la bibliothèque sous Linux). */
void shutdown();
/* Indique si l'initialisation a réussi. */
bool isInitialized();
/* Copie le framebuffer dans un tampon RGB pré-alloué (largeur*hauteur*3). */
bool captureFramebuffer(int x, int y, int width, int height, unsigned char* buffer);

} /* namespace OpenGL */
} /* namespace ccxac */

#endif /* CCXAC_OPENGL_H */
