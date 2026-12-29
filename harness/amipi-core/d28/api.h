/* Private MiniGL 2.24 OS4 context adapter. */
static struct Library *lib28;
static struct MiniGLIFace *m28;
static unsigned depth28=16,buffers28=2,win28=0;
static void MGLInit(void){
    lib28=OpenLibrary(COM_CheckParm("-warp28")?"RAM:T23Q/minigl.library":"minigl.library",2);
    m28=lib28?(void*)GetInterface(lib28,"main",1,0):0;
    Con_Printf("D28 lib=%d interface=%d\n",lib28!=0,m28!=0);
}
static void MGLTerm(void){
    if(m28)DropInterface((void*)m28);
    if(lib28)CloseLibrary(lib28);
    m28=0;lib28=0;
}
#define mglChooseVertexBufferSize(x) ((void)0)
#define mglChoosePixelDepth(x) (depth28=(x))
#define mglChooseNumberOfBuffers(x) (buffers28=(x))
#define mglChooseWindowMode(x) (win28=(x))
#define mglProposeCloseDesktop(x) ((void)0)
static void *mglCreateContext(int x,int y,int w,int h){
    struct TagItem tags[]={{MGLCC_Width,w},{MGLCC_Height,h},{MGLCC_Windowed,win28},{MGLCC_PixelDepth,depth28},{MGLCC_Buffers,buffers28},{MGLCC_VertexBufferSize,16000},{TAG_DONE,0}};
    mini_CurrentContext=m28?m28->CreateContext(m28,tags):0;
    return mini_CurrentContext;
}
#define MGLSetState(c,p,on) ((on)?glEnable(p):glDisable(p))
#define MGLSwitchDisplay(c) mglSwitchDisplay()
#define MGLLockDisplay(c) mglLockDisplay()
#define MGLUnlockDisplay(c) mglUnlockDisplay()
#define MGLResizeContext(c,w,h) mini_CurrentContext->ResizeContext(mini_CurrentContext,w,h)
void GLTexParameteri(struct GLContextIFace *g,GLenum a,GLenum b,GLint v){g->GLTexParameteri(g,a,b,v);}
void pixels28(void){
    if(COM_CheckParm("-warp28"))return;
    static unsigned char p[32*32*4];
    unsigned changes=0,lit=0;
    glReadPixels(304,224,32,32,GL_RGBA,GL_UNSIGNED_BYTE,p);
    for(unsigned i=0;i<sizeof p;i+=4){
        if(p[i]|p[i+1]|p[i+2])lit++;
        if(i && (p[i]!=p[i-4] || p[i+1]!=p[i-3] || p[i+2]!=p[i-2]))changes++;
    }
    Con_Printf("D28 center lit=%u changes=%u\n",lit,changes);
}
