# Frame map

These are the passes and compute dispatches of one frame, written by the runtime's frame dump (F12 with rb4_gfxstats.txt). Each entry gives the render targets, the draw count, the shader hashes, and the images it reads or writes. PLAN.md has the guessed role of each pass.

## Dump 20261206-151644

```
pass000_rt0_2335f0000 60x34 R8Unorm draws 2 pixel shaders 0x44fdf01b55a 0x7cdef3448d3
  reads pass000_tex0_2c34abc00 32x1 R16Sfloat
pass001_rt0_2335f8000 60x34 R8Unorm draws 1 pixel shaders 0x2a8c32f2e3a
  reads pass001_tex0_2335f0000 60x34 R8Unorm
pass002_rt0_240990000 1920x1080 A2B10G10R10UnormPack32 draws 17 pixel shaders 0x10ae1173b2e 0x10ae1173b2f 0x7574f53d4af 0xec57febeaf1
pass003_rt0_240198000 1920x1080 R8G8B8A8Srgb draws 167 pixel shaders 0xf8589749ae 0x11a7ec06904 0x19eb17fce1f 0x2dd0bb449a0 0x32e7fa5e474 0x495033a2b1c 0x495033a2b1d 0x5c1f08f4815 0x61ceed2c542 0x65f39eb3785 0x860003b5a1c 0x860003b5a1f 0x8b43237b4f4 0x8b8661cbaf2 0xb2e146bc3e2 0xb91ee03c2f5 0xc03ede5b474 0xc2c09024eda 0xecd90104415 0xf49430032cb 0xf553eae6f03 0xf67e074d569
pass003_rt1_240990000 1920x1080 A2B10G10R10UnormPack32 draws 167 pixel shaders 0xf8589749ae 0x11a7ec06904 0x19eb17fce1f 0x2dd0bb449a0 0x32e7fa5e474 0x495033a2b1c 0x495033a2b1d 0x5c1f08f4815 0x61ceed2c542 0x65f39eb3785 0x860003b5a1c 0x860003b5a1f 0x8b43237b4f4 0x8b8661cbaf2 0xb2e146bc3e2 0xb91ee03c2f5 0xc03ede5b474 0xc2c09024eda 0xecd90104415 0xf49430032cb 0xf553eae6f03 0xf67e074d569
pass004_rt0_23ee30000 1920x1080 B10G11R11UfloatPack32 draws 2 pixel shaders 0x6581851eb86 0x71b4fac2954
pass004_rt1_240198000 1920x1080 R8G8B8A8Srgb draws 2 pixel shaders 0x6581851eb86 0x71b4fac2954
pass004_rt2_240990000 1920x1080 A2B10G10R10UnormPack32 draws 2 pixel shaders 0x6581851eb86 0x71b4fac2954
  reads pass004_tex0_23f628000 1920x1080 D32SfloatS8Uint
  reads pass004_tex1_2727e2000 256x256 Bc5UnormBlock
  reads pass004_tex2_2ce49c000 256x256 Bc5UnormBlock
  reads pass004_tex3_2ce446000 512x512 Bc5UnormBlock
  reads pass004_tex4_2ce4b2000 256x256 Bc1RgbaSrgbBlock
  reads pass004_tex5_2ce4bd000 512x512 Bc3SrgbBlock
pass005_rt0_230808000 960x540 A2B10G10R10UnormPack32 draws 1 pixel shaders 0x5ad518604df
pass006_rt0_22f508000 1920x1080 B10G11R11UfloatPack32 draws 58 pixel shaders 0x8f095e698 0x354946cf5f 0x12a0f308c67 0x146b3836446 0x15cfc0af05d 0x2e3301b34f3 0x33bc3193b45 0x3b088d0d500 0x65218c547f1 0x70e3b37bae9 0x803b5f8d032 0x8188acbf9c5 0x87f1b04dcba 0x8c956d2e8e8 0x904b3ce4d91 0x977ed710af9 0x998512b9734 0x9ead4eec930 0xa7c674ffc3b 0xd43c6a7b0bf 0xe517302eb7f 0xe5904506dc5 0xf1354687e7f
pass007_rt0_22ed10000 1920x1080 R8G8B8A8Srgb draws 1 pixel shaders 0x5fb82ea80b9
  reads pass007_tex0_22f508000 1920x1080 B10G11R11UfloatPack32
```

## Dump 20261206-153054

```
dispatch000 after pass000: compute 0x25c892f8, 8x5x1 groups
  uses dispatch000_img0_2335f0000 60x34 R8Unorm
pass000_rt0_2335f0000 60x34 R8Unorm draws 2 pixel shaders 0x44fdf01b55a 0x7cdef3448d3
  reads pass000_tex0_2c602b000 32x1 R16Sfloat
dispatch001 after pass001: compute 0x6bb066ba, 240x135x1 groups
  uses dispatch001_img0_23ee30000 1920x1080 B10G11R11UfloatPack32
  uses dispatch001_img1_22f508000 1920x1080 B10G11R11UfloatPack32
dispatch002 after pass001: compute 0x4c12453d, 9216x1x1 groups
pass001_rt0_2335f8000 60x34 R8Unorm draws 1 pixel shaders 0x2a8c32f2e3a
  reads pass001_tex0_2335f0000 60x34 R8Unorm
pass002_rt0_240990000 1920x1080 A2B10G10R10UnormPack32 draws 23 pixel shaders 0x10ae1173b2e 0x10ae1173b2f 0x7574f53d4af 0xec57febeaf1
pass003_rt0_240198000 1920x1080 R8G8B8A8Srgb draws 194 pixel shaders 0xf8589749ae 0x11a7ec06904 0x19eb17fce1f 0x27e1b9dcdbf 0x2dd0bb449a0 0x32e7fa5e474 0x393cf137ba2 0x495033a2b1c 0x495033a2b1d 0x5c1f08f4815 0x61ceed2c542 0x860003b5a1c 0x860003b5a1f 0xb2e146bc3e2 0xb91ee03c2f5 0xc2c09024eda 0xd34b93e61f1 0xf49430032cb 0xf553eae6f02 0xf553eae6f03 0xf67e074d569
pass003_rt1_240990000 1920x1080 A2B10G10R10UnormPack32 draws 194 pixel shaders 0xf8589749ae 0x11a7ec06904 0x19eb17fce1f 0x27e1b9dcdbf 0x2dd0bb449a0 0x32e7fa5e474 0x393cf137ba2 0x495033a2b1c 0x495033a2b1d 0x5c1f08f4815 0x61ceed2c542 0x860003b5a1c 0x860003b5a1f 0xb2e146bc3e2 0xb91ee03c2f5 0xc2c09024eda 0xd34b93e61f1 0xf49430032cb 0xf553eae6f02 0xf553eae6f03 0xf67e074d569
dispatch003 after pass004: compute 0x25c892f8, 240x135x1 groups
  uses dispatch003_img0_23ee30000 1920x1080 B10G11R11UfloatPack32
pass004_rt0_23ee30000 1920x1080 B10G11R11UfloatPack32 draws 3 pixel shaders 0x6581851eb86
pass004_rt1_240198000 1920x1080 R8G8B8A8Srgb draws 3 pixel shaders 0x6581851eb86
pass004_rt2_240990000 1920x1080 A2B10G10R10UnormPack32 draws 3 pixel shaders 0x6581851eb86
dispatch004 after pass005: compute 0xdc0506d6, 120x68x1 groups
  uses dispatch004_img0_23f628000 1920x1080 D32SfloatS8Uint
  uses dispatch004_img1_241188000 1920x1080 R16Unorm
dispatch005 after pass005: compute 0xbc228aab, 60x34x1 groups
  uses dispatch005_img0_241188000 1920x1080 R16Unorm
  uses dispatch005_img1_2415c0000 60x34 R16G16Unorm
dispatch006 after pass005: compute 0xffbdc185, 1x1x1 groups
dispatch007 after pass005: compute 0x313b608e, 15x17x1 groups
  uses dispatch007_img0_2415c0000 60x34 R16G16Unorm
  uses dispatch007_img1_2335f8000 60x34 R8Unorm
pass005_rt0_230808000 960x540 A2B10G10R10UnormPack32 draws 1 pixel shaders 0x5ad518604df
dispatch008 after pass006: compute 0x4c12453d, 9216x1x1 groups
pass006_rt0_22f508000 1920x1080 B10G11R11UfloatPack32 draws 15 pixel shaders 0x15cfc0af05d 0x33bc3193b45 0x3b088d0d500 0x65218c547f1 0x70e3b37bae9 0x803b5f8d032 0x8188acbf9c5 0x8c956d2e8e8 0x977ed710af9 0x9ead4eec930 0xa7c674ffc3b 0xd43c6a7b0bf 0xf1354687e7f
dispatch009 after pass007: compute 0xf3913eab, 120x68x1 groups
  uses dispatch009_img0_22f508000 1920x1080 B10G11R11UfloatPack32
  uses dispatch009_img1_22fd00000 1920x1080 B10G11R11UfloatPack32
  uses dispatch009_img2_2333b0000 960x540 R8G8B8A8Uint
dispatch010 after pass007: compute 0x2aaa776e, 120x68x1 groups
  uses dispatch010_img0_2333b0000 960x540 R8G8B8A8Uint
  uses dispatch010_img1_233170000 1920x1080 R8Unorm
dispatch011 after pass007: compute 0x945898c5, 120x68x1 groups
  uses dispatch011_img0_233170000 1920x1080 R8Unorm
  uses dispatch011_img1_232f30000 1920x1080 R8Unorm
dispatch012 after pass007: compute 0x28080e22, 120x68x1 groups
  uses dispatch012_img0_232f30000 1920x1080 R8Unorm
  uses dispatch012_img1_22fd00000 1920x1080 B10G11R11UfloatPack32
  uses dispatch012_img2_22f508000 1920x1080 B10G11R11UfloatPack32
dispatch013 after pass007: compute 0x4c12453d, 9216x1x1 groups
pass007_rt0_22f508000 1920x1080 B10G11R11UfloatPack32 draws 4 pixel shaders 0x8c956d2e8e8 0x998512b9734
dispatch014 after pass008: compute 0x411808f0, 240x135x1 groups
  uses dispatch014_img0_241188000 1920x1080 R16Unorm
  uses dispatch014_img1_2335f8000 60x34 R8Unorm
  uses dispatch014_img2_2d1013000 256x256 R8G8B8A8Unorm
  uses dispatch014_img3_240990000 1920x1080 A2B10G10R10UnormPack32
  uses dispatch014_img4_2415c8000 1920x1080 R32Sfloat
pass008_rt0_22f508000 1920x1080 B10G11R11UfloatPack32 draws 39 pixel shaders 0x8f095e698 0x354946cf5f 0x12a0f308c67 0x146b3836446 0x2e3301b34f3 0x87f1b04dcba 0x8c956d2e8e8 0x904b3ce4d91 0x998512b9734 0xe517302eb7f 0xe5904506dc5
pass009_rt0_22e510000 1920x1080 R8G8B8A8Srgb draws 1 pixel shaders 0x5fb82ea80b9
  reads pass009_tex0_22f508000 1920x1080 B10G11R11UfloatPack32
```

