// Rocks.h

#ifndef _ROCKS
#define _ROCKS

#include "Placements.h"
#include "MCObjects.h"
#include <math.h>
#include <map>

class RockMgr;
class TNnode;
class TNtexture;
class Texture;
class Rock3DData;
class Rock3DMgr;


#define TEST_ADAPTIVE

#define MAX_ROCK_STATS 8
class Rock : public Placement
{
 public:
	Rock(PlacementMgr&, Point4DL&,int);
	virtual bool set_terrain(PlacementMgr  &mgr);
};
class RockMgr : public PlacementMgr
{
protected:
public:
    static TNode *default_noise;
	virtual Placement *make(Point4DL&,int);
	double  rdist,pdist;
	double  rx,ry;
	TNode   *rnoise;
	TNode   *vnoise;

	~RockMgr();
	RockMgr(int);

	virtual void init();
};

class Rock3DObjMgr : public PlaceObjMgr
{
	// 1. GLVertex first — used by everything else
	struct GLVertex {
		float pos[3];          // offset 0  (12 bytes)
		float normal[3];       // offset 12 (12 bytes)
		float templatePos[4];  // offset 24 (16 bytes)
		float faceNormal[4];   // offset 40 (16 bytes)
		float color[3];        // offset 56 (12 bytes)
	};                         // total: 68 bytes

	// 2. RockInstance — used by InstanceVBO and LODBatch
	struct RockInstance {
		float eyeCenter[3];
		float rockSize;
		float rval;
		float ht;        // placement elevation * Rscale, for fog (was pad[0])
		float density;   // placement fog density (TNfog), for fog (was pad[1])
		float pad[1];
	};

	// 3. TemplateMeshVBO — uses GLVertex
	struct TemplateMeshVBO {
		GLuint vbo = 0;
		int vertexCount = 0;
		void upload(const std::vector<GLVertex>& vertices) {
			cleanup();
			if (vertices.empty()) return;
			glGenBuffers(1, &vbo);
			glBindBuffer(GL_ARRAY_BUFFER, vbo);
			glBufferData(GL_ARRAY_BUFFER,
						 vertices.size() * sizeof(GLVertex),
						 vertices.data(), GL_STATIC_DRAW);
			glBindBuffer(GL_ARRAY_BUFFER, 0);
			vertexCount = (int)vertices.size();
		}
		void cleanup() {
			if (vbo) { glDeleteBuffers(1, &vbo); vbo = 0; }
			vertexCount = 0;
		}
		bool valid() const { return vbo != 0 && vertexCount > 0; }
	};

	// 4. InstanceVBO — uses RockInstance
	struct InstanceVBO {
		GLuint vbo = 0;
		int instanceCount = 0;
		void upload(const std::vector<RockInstance>& instances) {
			if (instances.empty()) { instanceCount = 0; return; }
			if (!vbo) glGenBuffers(1, &vbo);
			glBindBuffer(GL_ARRAY_BUFFER, vbo);
			glBufferData(GL_ARRAY_BUFFER,
						 instances.size() * sizeof(RockInstance),
						 instances.data(), GL_DYNAMIC_DRAW);
			glBindBuffer(GL_ARRAY_BUFFER, 0);
			instanceCount = (int)instances.size();
		}
		void cleanup() {
			if (vbo) { glDeleteBuffers(1, &vbo); vbo = 0; }
			instanceCount = 0;
		}
	};

	
	// 5. LODBatch — uses TemplateMeshVBO and InstanceVBO
	struct LODBatch {
		TemplateMeshVBO templateVBO;
		InstanceVBO instanceVBO;
		std::vector<RockInstance> instances;
		int lodLevel   = 0;
		int instanceId = 0;
		void cleanup() {
			templateVBO.cleanup();
			instanceVBO.cleanup();
			instances.clear();
		}
	};                     // total: 68 bytes
	struct VBOBatch {
	    int lodLevel;
	    int instanceId; 
	    std::vector<GLVertex> glVertices;  // replaces 5 separate vectors
	    	    
	    GLuint vboVertices = 0;  // single interleaved VBO
	    int uploadedVertexCount = 0;
	    
	    void clear() {
	        glVertices.clear();
	    }
	    
	    void deleteVBOs() {
	        if (vboVertices) glDeleteBuffers(1, &vboVertices);
	        vboVertices = 0;
	    }
	};
	struct BatchKey {
		int resolution;
		int instanceId;
		
		BatchKey(int r, int i) : resolution(r), instanceId(i) {}
		
		bool operator<(const BatchKey& other) const {
			if (resolution != other.resolution) return resolution < other.resolution;
			return instanceId < other.instanceId;
		}
	};
	struct AdaptiveBatch {
	    VBOBatch vbo;
	    Point eyeCenter;
	    float rockSize = 1.0f;
	    float rval = 0.0f;
	    float ht = 0.0f;        // placement elevation * Rscale, for fog
	    float density = 0.0f;   // placement fog density (TNfog), for fog
	    int instanceId = 0;
	    
	    void clear() { vbo.clear(); }
	    void deleteVBOs() { vbo.deleteVBOs(); }
	};
    // ---- per-layer render state --------------------------------------------
    // NOTE: the owning TerrainProperties is deleted and reallocated on every
    // frame by TerrainMgr::init_render() (Td.properties.free()), so this state
    // cannot live in instance members - it would be destroyed between the move
    // pass that builds it and the render-only pass that draws it. It stays
    // static, keyed by terrain layer id so that layers don't overwrite each
    // other's placements and batches.
    struct LayerState {
        ValueList<PlaceData*>        data;
        std::map<int, AdaptiveBatch> adaptiveBatches;
        std::map<BatchKey, LODBatch> lodBatches;
        LayerState() : data(2000, 2000) {}
        // ValueList/Array own a malloc'd buffer and define no copy ctor, so a
        // shallow copy would double-free. std::map::operator[] constructs in
        // place, so nothing here needs to be copyable.
        LayerState(const LayerState&) = delete;
        LayerState& operator=(const LayerState&) = delete;
    };
    static std::map<int, LayerState> layers;

    static MCObjTreeMgr rockTreeMgr;
    void applyAdaptiveAttributes(std::vector<MCTriangle>& mesh,
                                 Rock3DMgr* pmgr, double isoNoiseAmpl);

	void applyVertexAttributes(MCObject* rock, double amplitude, TNode *tv, TNode *tc);
	MCObject* getTemplateForLOD(Rock3DData *s);
    void rebuild();
    void calibrate();
    std::vector<Rock3DObjMgr::GLVertex> buildTemplateVertices(MCObject* tmpl);
    void renderLODBatch(LODBatch& lbatch, GLhandleARB program);
	
public:	
    static int maxTexs;
    static int lodCacheHits;
    static int lodCacheMisses;
    static int templates_per_lod;
    static std::map<int, MCObject*> lodTemplates;
 
    // Accessor for this manager's layer state. Only valid once objs has been
    // populated (layer() reads objs[0]->layer); callers guard on objs.size.
    LayerState& LS() { return layers[layer()]; }

    static MCObjectManager rocks;  
    void freeLODTemplates();
    static void fixupAdaptiveNormals(std::vector<MCTriangle>& mesh);
    static void freeAll();   // drop all layer state + GPU buffers (scene teardown)

    ~Rock3DObjMgr();
    
    void renderBatch(VBOBatch& batch, GLhandleARB program, const AdaptiveBatch& ab);
    void uploadBatchVBOs(VBOBatch& batch);
    void addTriangleToBatch(VBOBatch& batch, const MCTriangle& tri, Rock3DData* s,
                            const Point& right, const Point& forward,
                            const Point& rockEyeCenter, double rockSize);
    SurfaceFunction makeRockField(Rock3DMgr* pmgr,bool mode);
    
	void free();
	int placements(){ return objs.size ? LS().data.size : 0;}
	static double maxDist();   // farthest placement from the eye (+ its radius), all layers
	static void getCasters(std::vector<PlaceCaster> &out, double minpts);
	void collect();
	const char *name() { return "Rocks3D";}
    bool setProgram();
    void render();
	void render_zvals();
	void render_shadows();
    void render_objects();
    void clear();	
    bool supports_shadows() { return true;}
 
};

class Rock3DData : public PlaceData
{
public:
	Rock3DData(Placement *s) : PlaceData(s){}
    double value();
};

class Rock3D : public PlaceObj
{
 public:
	GLuint   texid;
	Rock3D(int l, TNode *e);
    PlacementMgr *mgr();
    bool setProgram();
    bool initProgram();
    void invalidateTexture();
};

class Rock3DMgr : public PlacementMgr
{
protected:
public:
	struct NoiseCalib {
		double scale = 1.0;
		double offset = 0.0;
		bool calibrated = false;
	};
	struct RockLodEntry {
	    int    res;     // voxel resolution
	    double maxPts;  // upper bound for pts (pts < maxPts)
	};

	static const RockLodEntry kRockLodTable[MAX_ROCK_STATS];
    static int getLodIndex(int scaledRes, double resScale);

	NoiseCalib noiseCalib;
	ValueList<TNtexture *> texs;
	TNode   *vnoise;
	TNode   *rnoise;
	TNode   *color;
	static int stats[MAX_ROCK_STATS][5];
	static void clearStats();
	static void printStats();
	static void setStats(int,int,bool);
	static int getLODResolution(double pts);
	static double resScale,adaptThreshold;
	static double noiseFactor,maxDepth,minPointsize;


 	Rock3DMgr(int);
	Placement *make(Point4DL&,int);
	PlaceData *make(Placement*s);
	void eval();
	void init();
};


#endif
