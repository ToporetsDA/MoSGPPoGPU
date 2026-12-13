{
    "variables": {
        "opencl_sdk%": "C:/MyProjects/SDKs/OpenCL-SDK/OpenCL-SDK-v2026.05.29-Win-x64"
    },
    
    "targets": [
        {
            "target_name": "gpu_native",

            "sources": [
                "<!@(node -e \"const fs = require('fs'); function walk(dir) { return fs.readdirSync(dir, {withFileTypes: true}).flatMap(d => d.isDirectory() ? walk(dir + '/' + d.name) : (d.name.endsWith('.cpp') ? [dir + '/' + d.name] : [])); } console.log(walk('src').join(' '));\")"
            ],

            "include_dirs": [
                "<!@(node -p \"require('node-addon-api').include\")",
                "<(opencl_sdk)/include"
            ],

            "dependencies": [
                "<!(node -p \"require('node-addon-api').targets\"):node_addon_api"
            ],

            "msvs_settings": {
                "VCCLCompilerTool": {
                    "ExceptionHandling": "Sync",

                    "AdditionalOptions": [
                        "/EHsc"
                    ],

                    "AdditionalOptions!": [
                        "-fprofile-use=$(SolutionDir)node.profdata"
                    ]
                },

                "VCLinkerTool": {
                    "AdditionalOptions!": [
                        "-fprofile-use=$(SolutionDir)node.profdata"
                    ]
                }
            },

            "libraries": [
                "<(opencl_sdk)/lib/OpenCL.lib"
            ],

            "defines": [
                "CL_TARGET_OPENCL_VERSION=120"
            ]
        }
    ]
}