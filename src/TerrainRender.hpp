#pragma once
#include "TerrainField.hpp"
#include "SunShadows.hpp"
#include "raylib.h"
#include <array>
#include <string>

namespace flart {
class TerrainRender {
public:
    bool Draw(const fieldlite::MapPreset& map,const fieldlite::TerrainField& field,
              const fieldlite::SunShadows& sun,float wet=0) {
        const int id=static_cast<int>(map.terrain);
        if(id<=0||id>=int(cache_.size()))return false;
        auto& e=cache_[id];
        if(e.model.meshCount==0)Create(e,map,field);
        if(e.model.meshCount==0)return false;
        const auto gray=static_cast<unsigned char>(255-31*std::clamp(wet,0.f,1.f));
        const Color paint=id==1?Color{gray,gray,static_cast<unsigned char>(gray*.93f),255}:
                                    Color{gray,gray,gray,255};
        sun.DrawModelLit(e.model,{0,0,0},1,paint);
        return true;
    }
    void Unload(){
        for(auto& e:cache_){
            if(e.model.meshCount)UnloadModel(e.model);
            if(e.texture.id)UnloadTexture(e.texture);
            e={};
        }
    }
private:
    struct Entry{Model model{};Texture2D texture{};};
    std::array<Entry,4> cache_{};
    static void Create(Entry& e,const fieldlite::MapPreset& map,const fieldlite::TerrainField& field){
        constexpr int edge=73;
        const float h=map.halfSize;
        Mesh mesh{};
        mesh.vertexCount=edge*edge;mesh.triangleCount=2*(edge-1)*(edge-1);
        mesh.vertices=static_cast<float*>(MemAlloc(sizeof(float)*mesh.vertexCount*3));
        mesh.normals=static_cast<float*>(MemAlloc(sizeof(float)*mesh.vertexCount*3));
        mesh.texcoords=static_cast<float*>(MemAlloc(sizeof(float)*mesh.vertexCount*2));
        mesh.indices=static_cast<unsigned short*>(MemAlloc(sizeof(unsigned short)*mesh.triangleCount*3));
        const auto c=[h](int i){return -h+2*h*i/(edge-1);};
        float tile=map.hasWater?5.3f:map.railYard?6.0f:7.0f;
        for(int z=0;z<edge;++z)for(int x=0;x<edge;++x){
            const int i=z*edge+x;
            const float X=c(x),Z=c(z);
            const float Y=field.At(X,Z)-.12f;
            const auto normal=Vector3Normalize({field.At(X-.65f,Z)-field.At(X+.65f,Z),1.3f,
                                               field.At(X,Z-.65f)-field.At(X,Z+.65f)});
            mesh.vertices[i*3]=X;mesh.vertices[i*3+1]=Y;mesh.vertices[i*3+2]=Z;
            mesh.normals[i*3]=normal.x;mesh.normals[i*3+1]=normal.y;mesh.normals[i*3+2]=normal.z;
            mesh.texcoords[i*2]=X/tile;mesh.texcoords[i*2+1]=Z/tile;
        }
        int index=0;
        for(unsigned short z=0;z<edge-1;++z)for(unsigned short x=0;x<edge-1;++x){
            const unsigned short l=z*edge+x;
            const unsigned short ids[]={l,static_cast<unsigned short>(l+edge),static_cast<unsigned short>(l+1),
                static_cast<unsigned short>(l+1),static_cast<unsigned short>(l+edge),static_cast<unsigned short>(l+edge+1)};
            for(auto n:ids)mesh.indices[index++]=n;
        }
        UploadMesh(&mesh,false);
        e.model=LoadModelFromMesh(mesh);
        const std::string src=std::string("assets/surfaces/")+(map.hasWater?"concrete":map.railYard?"gravel":"grass")+".png";
        const std::string beside=std::string(GetApplicationDirectory())+src;
        e.texture=LoadTexture((FileExists(beside.c_str())?beside:src).c_str());
        if(e.texture.id){
            GenTextureMipmaps(&e.texture);SetTextureWrap(e.texture,TEXTURE_WRAP_REPEAT);
            SetTextureFilter(e.texture,TEXTURE_FILTER_ANISOTROPIC_8X);
            e.model.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture=e.texture;
        }else e.model.materials[0].maps[MATERIAL_MAP_DIFFUSE].color=Color{113,124,111,255};
    }
};
}
