// Export the actual AutoSpace lobby builders without approximating their geometry.
// This tool executes the native level population functions against a recording
// context. The browser uses the extracted meshes as a preview, not the native renderer.
#include "Source/Levels/StudioLobbyWorldBuilder.h"
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <string>
#include <vector>
#include <iostream>
using namespace AutoSpace;
using namespace Frontier;
using namespace Frontier::World;
using namespace Frontier::Mathematics;
using namespace Frontier::GeometricRaster;
using namespace Frontier::Codecs;

static std::string q(std::string_view s) { std::ostringstream o; o<<'"'; for(unsigned char c:s) { if(c=='"'||c=='\\') o<<'\\'<<c; else if(c=='\n') o<<"\\n"; else if(c>=32) o<<c; } o<<'"'; return o.str(); }
static std::string v(Axis3D p) { std::ostringstream o; o<<std::setprecision(9)<<'['<<p.X<<','<<p.Z<<','<<-p.Y<<']'; return o.str(); }
static std::string c(LinearRGB p) { std::ostringstream o; o<<std::setprecision(9)<<'['<<p.R<<','<<p.G<<','<<p.B<<']'; return o.str(); }
struct Exporter : IStudioLobbySceneBuilderContext {
    AssembledControlVehicle vehicle; StudioMaterialPalette palette; WorldSceneSpecification scene; WorldInstanceRegister registry;
    std::ofstream binary; std::vector<std::string> rows, ids, presets; unsigned next=0;
    Exporter(const std::string& output, const std::string& root) : binary(output, std::ios::binary) {
      std::string err;
      if(!ControlVehicleSurfaceDecoder::DecodeAssembledVehicle(root,VehicleCoordinateConvention::FrontierWorldZUp,vehicle,err)) throw std::runtime_error(err);
      RegisterStudioBaseMaterials(scene.MaterialRegister,palette);
    }
    const AssembledControlVehicle& InspectControlVehicle() const noexcept override { return vehicle; }
    const StudioMaterialPalette& InspectMaterialPalette() const noexcept override { return palette; }
    WorldSceneSpecification& AccessWorldScene() noexcept override { return scene; }
    WorldInstanceRegister& AccessWorldRegister() noexcept override { return registry; }
    InstanceToken token(std::string id) { ids.push_back(id); return {next++,1,1}; }
    std::string parent(InstanceToken t) { return t.QueryValid() && t.SlotIndex<ids.size() ? q(ids[t.SlotIndex]) : "null"; }
    std::string prefix(std::string id,std::string_view title,std::string_view description,std::string kind,InstanceToken p) { return "{\"id\":"+q(id)+",\"name\":"+q(title)+",\"description\":"+q(description)+",\"kind\":"+q(kind)+",\"parent\":"+parent(p); }
    InstanceToken CreateFolderEntry(std::string_view title,std::string_view desc,InstanceToken p) override { auto id="folder-"+std::to_string(next); rows.push_back(prefix(id,title,desc,"group",p)+"}"); return token(id); }
    InstanceToken AppendSurfaceEntity(std::string_view stable,std::string_view title,std::string_view desc,StudioBuiltMesh mesh,Axis3D pos,uint16_t fallback,InstanceToken p,bool shadows) override {
      std::string id(stable); auto offset=(uint64_t)binary.tellp();
      // Each triangle has three positions, normals and UVs followed by its material slot.
      for(size_t i=0;i<mesh.Network.Faces.size();i++) {
        auto &face=mesh.Network.Faces[i]; auto edge=face.BoundaryLoopEdgeIndex;
        for(int k=0;k<3;k++) { auto &e=mesh.Network.Edges[edge]; auto &vertex=mesh.Network.Vertices[e.OriginVertexIndex];
          auto normal=vertex.Normal; if(mesh.AuthoredCornerNormals.size()>=i*9+k*3+3) { auto n=i*9+k*3; normal={mesh.AuthoredCornerNormals[n],mesh.AuthoredCornerNormals[n+1],mesh.AuthoredCornerNormals[n+2]}; }
          float x[8]={vertex.Axes.X,vertex.Axes.Z,-vertex.Axes.Y, normal.X,normal.Z,-normal.Y,e.ParameterUV.U,e.ParameterUV.V}; binary.write((char*)x,sizeof x); edge=e.NextEdgeIndex;
        }
        uint32_t slot=face.PartGroupOrdinal ? face.PartGroupOrdinal : fallback; binary.write((char*)&slot,4);
      }
      std::ostringstream extra; extra<<",\"position\":"<<v(pos)<<",\"offset\":"<<offset<<",\"triangles\":"<<mesh.Network.Faces.size()<<",\"materialSlot\":"<<fallback<<",\"shadows\":"<<(shadows?"true":"false")<<'}'; rows.push_back(prefix(id,title,desc,"surface",p)+extra.str()); return token(id);
    }
    InstanceToken AppendLuminaireEntity(std::string_view title,std::string_view desc,std::string_view tag,Axis3D pos,const LuminaireInstanceParameters& params,InstanceToken p) override { auto id="light-"+std::to_string(next); std::ostringstream e; e<<",\"position\":"<<v(pos)<<",\"form\":"<<(int)params.LuminaireFormOrdinal<<",\"colour\":"<<c({params.PeakLuminanceR,params.PeakLuminanceG,params.PeakLuminanceB})<<",\"range\":"<<params.RangeMeters<<",\"cone\":"<<params.OuterConeDegrees<<",\"domain\":"<<q(tag); if(params.LuminaireFormOrdinal==2 && !scene.AreaLights.empty()) { const auto& light=scene.AreaLights.back(); auto direction=EvaluateCross(light.RightTangent,light.UpBitangent); e<<",\"direction\":"<<v(direction)<<",\"width\":"<<light.HalfWidthMeters*2<<",\"height\":"<<light.HalfHeightMeters*2; } else if(params.LuminaireFormOrdinal==3 && !scene.PhotometricRadiators.empty()) {e<<",\"direction\":"<<v(scene.PhotometricRadiators.back().BeamAxis);} e<<'}'; rows.push_back(prefix(id,title,desc,"light",p)+e.str()); return token(id); }
    InstanceToken AppendCameraEntity(std::string_view title,std::string_view desc,Axis3D pos,const CameraInstanceParameters& params,InstanceToken p,bool editor) override { auto id=editor?std::string("camera"):"camera-"+std::to_string(next); std::ostringstream e;e<<",\"position\":"<<v(pos)<<",\"focal\":"<<params.FocalLengthMillimeters<<",\"sensor\":"<<params.SensorWidthMillimeters<<",\"editor\":"<<(editor?"true":"false")<<'}'; rows.push_back(prefix(id,title,desc,"camera",p)+e.str());return token(id); }
    void AppendAtmosphereEntity(std::string_view title,std::string_view desc,const AtmosphereInstanceParameters&,InstanceToken p) override { auto id="atmosphere-"+std::to_string(next); rows.push_back(prefix(id,title,desc,"atmosphere",p)+"}"); token(id); }
    void AppendParticleEmitter(std::string_view id,std::string_view title,std::string_view desc,std::string_view type,Axis3D pos,uint32_t count,float rate,InstanceToken p) override { std::ostringstream e;e<<",\"position\":"<<v(pos)<<",\"template\":"<<q(type)<<",\"count\":"<<count<<",\"rate\":"<<rate<<'}';rows.push_back(prefix(std::string(id),title,desc,"particle",p)+e.str());token(std::string(id)); }
    void AppendCameraPreset(StudioCameraPresetView p) override { presets.push_back("{\"id\":"+q(p.Id)+",\"name\":"+q(p.Label)+",\"eye\":"+v(p.Camera.CameraOrigin)+",\"target\":"+v(p.Camera.TargetPoint)+",\"fov\":"+std::to_string(p.Camera.VerticalFovRadians)+"}"); }
    void IncrementVehicleCount() noexcept override {}
    void save(const std::string& path) {
      std::ofstream out(path); out<<"{\"rows\":["; for(size_t i=0;i<rows.size();i++) out<<(i?",":"")<<rows[i]; out<<"],\"materials\":[";
      for(uint32_t i=0;i<scene.MaterialRegister.QuerySlotCount();i++) { auto &m=scene.MaterialRegister.InspectAuthoredMaterial((uint16_t)i); if(i)out<<',';out<<"{\"name\":"<<q(m.MaterialName)<<",\"colour\":"<<c(m.Diffuse.BaseColor)<<",\"metalness\":"<<m.Specular.Metalness<<",\"roughness\":"<<m.Specular.Roughness<<'}'; }
      out<<"],\"presets\":[";for(size_t i=0;i<presets.size();i++)out<<(i?",":"")<<presets[i];out<<"],\"sky\":"<<c(scene.SkyRadiance)<<",\"sun\":"<<v(scene.Sun.DirectionToSun)<<",\"solar\":"<<c(scene.Sun.SolarIrradiance)<<"}";
    }
};
int main(int argc,char** argv) { if(argc!=4){std::cerr<<"usage: export LOBBY ROOT OUTPUT_PREFIX\n";return 1;} try { int n=std::stoi(argv[1]);if(n<1||n>3)return 2;std::string prefix=argv[3];Exporter ex(prefix+".bin",argv[2]);auto policy=LobbyPolicyEngine::BuildDefault(static_cast<StudioLobbyId>(n)); if(n==1)BuildLobby1CycloramaLevel(ex,policy);else if(n==2)BuildLobby2ForestStageLevel(ex,policy);else BuildLobby3RacingGarageLevel(ex,policy);ex.save(prefix+".json");return 0; } catch(const std::exception& e){ std::cerr<<e.what()<<'\n'; return 1; } }
