#!/usr/bin/env python3
################################################################################
#
#  Copyright (C) 2022-2026 Garrett Brown
#  This file is part of OASIS - https://github.com/eigendude/OASIS
#
#  SPDX-License-Identifier: Apache-2.0
#  See the file LICENSE.txt for more information.
#
################################################################################

import socket

from oasis.service import OasisService


# Match the local hostname used in Kodi's ROS topic names
HOSTNAME: str = (
    socket.gethostname().lower().rstrip(".").removesuffix(".local").replace("-", "_")
)


# Run the service
OasisService.run(HOSTNAME)
