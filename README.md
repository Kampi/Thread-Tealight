# Thread-Tealight

[![License](https://img.shields.io/badge/License-GPL%203.0-blue.svg)](https://opensource.org/license/gpl-3-0/)
[![Release](https://img.shields.io/github/v/release/Kampi/Thread-Tealight?sort=semver)](https://github.com/Kampi/Thread-Tealight/releases/latest)
[![PCB](https://github.com/Kampi/Thread-Tealight/actions/workflows/hw-pcb.yaml/badge.svg)](https://github.com/Kampi/Thread-Tealight/actions/workflows/hw-pcb.yaml)
[![Documentation](https://img.shields.io/badge/Documentation-HTML-007ec6?longCache=true&style=flat&logo=asciidoctor&colorA=555555)](https://Kampi.github.io/Thread-Tealight/)

## Table of Contents

- [Thread-Tealight](#thread-tealight)
  - [Table of Contents](#table-of-contents)
  - [About](#about)
  - [Directory Breakdown](#directory-breakdown)
  - [Ressources](#ressources)
  - [Maintainer](#maintainer)

## About

LED tealight with Thread (Fanstel BM15C with the nRF54L15) and a replaceable NiMH cell (2/3 AAA, 1.2 V, 400 mAh). The goal is to charge it on the charging pad of the IKEA SKATGÅS tealight set.

**Status:** Concept. The charging circuit is not final, because the output of the pad and the position of its contacts are not measured yet.

It is built with **KiCad** and integrates a full **CI/CD pipeline** using **KiBot**, ensuring reproducible outputs for documentation, manufacturing, and releases.

Key features:

- Open-source hardware design
- Automated generation of Gerber, BoM, and documentation via KiBot
- Workflow stages (DRAFT → PRELIMINARY → CHECKED → RELEASED) for structured releases
- Clear documentation and changelog to track progress
- Designed with collaboration and transparency in mind

Please check the [wiki](https://github.com/Kampi/Thread-Tealight/wiki) for more information about the project.

## Directory Breakdown

- **`.github`**: GitHub related files
- **`.gitignore`**: Ignored files list
- **`3d-print`**: Project related files for 3D printer
- **`cad`**: Project related CAD files
- **`docs`**: Configuration of the project website (`pages.json`)
- **`firmware`**: Matter over Thread firmware for the nRF Connect SDK, see [firmware/README.md](firmware/README.md)
- **`tealight`**: KiCad project for the PCB
- **`scripts`**: Additional scripts for CI/CD etc.
- **`LICENSE`**: Project license
- **`README.md`**: Project overview

## Ressources

- [KiBot Template](https://github.com/nguyen-v/KDT_Hierarchical_KiBot)
- [KiCad Project Template](https://github.com/Kampi/Template-Project)

## Maintainer

- [Daniel Kampert](mailto:DanielKampert@kampis-elektroecke.de)
