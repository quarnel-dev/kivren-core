{
    type = "ArtLabel",
    name = "artRewiredSearchPlate",
    HitArea = {},
    position = {0.0235, 0.0342,},
    size = {0.491, 0.0694,},
    Clip = true,
    style = {"DefaultStyles", "defStyleLabel",},
    Presentation = {
        Art = {
            {
                type = "Graphic",
                ID = 990151,
                texture = "art/ui/textures/rewired/map_toolbar.tga",
                states = {"Normal", "Active", "Hover", "Disabled", "Checked",},
            },
        },
    },
},

{
    type = "ArtLabel",
    name = "artKivrenSearchHint",
    HitArea = {},
    position = {0.279, 0.0773,},
    size = {0.0817, 0.0198,},
    Clip = true,
    style = {"DefaultStyles", "defStyleLabel",},
    Presentation = {
        Art = {
            {
                type = "Graphic",
                ID = 990152,
                texture = "art/ui/textures/rewired/search_hint.tga",
                states = {"Normal", "Active", "Hover", "Disabled", "Checked",},
            },
        },
    },
},

{
    type = "ArtLabel",
    name = "artKivrenEmptyCaret",
    visible = false,
    HitArea = {},
    position = {0.282, 0.0810,},
    size = {0.0011, 0.0135,},
    Clip = true,
    style = {"DefaultStyles", "defStyleLabel",},
    Presentation = {
        Art = {
            {
                type = "Rectangle",
                ID = 990153,
                colour = {255, 255, 255, 255,},
                states = {"Normal", "Active", "Hover", "Disabled", "Checked",},
            },
        },
    },
},

{
    type = "EditText",
    name = "editKivrenMapSearch",
    tooltip_text = "Search maps by name",
    tooltip_name = "tooltip",
    position = {0.279, 0.0725,},
    size = {0.083, 0.0296,},
    Clip = true,
    maxTextLength = 80,
    HitArea = {
        {
            type = "Rectangle",
            size = {1, 1,},
            position = {0, 0,},
        },
    },
    style = {"UIStyles", "_text_entry",},
    Presentation = {
        Art = {
            {
                type = "Rectangle",
                ID = 139770,
                colour = {0, 0, 0, 0,},
                states = {"Normal", "Active", "Hover", "Disabled", "Checked",},
            },
            {
                type = "Rectangle",
                ID = 139771,
                colour = {0, 0, 0, 0,},
                states = {"Normal", "Active", "Hover", "Disabled", "Checked",},
            },
            {
                type = "Text",
                ID = 139772,
                position = {0.025, 0.0625,},
                size = {0.96, 1,},
                padding = {0.018, 0,},
                fontname = "quorum medium bold13",
                textColourTop = {235, 235, 230, 255,},
                textColourBottom = {215, 215, 210, 255,},
                caretColourTop = {255, 255, 255, 255,},
                caretColourBottom = {255, 255, 255, 255,},
                states = {"Normal", "Disabled", "Active",},
            },
            {
                type = "Text",
                ID = 139773,
                position = {0.025, 0.0625,},
                size = {0.96, 1,},
                padding = {0.018, 0,},
                fontname = "quorum medium bold13",
                textColourTop = {235, 235, 230, 255,},
                textColourBottom = {215, 215, 210, 255,},
                caretColourTop = {255, 255, 255, 255,},
                caretColourBottom = {255, 255, 255, 255,},
                states = {"Hover", "Checked",},
            },
        },
    },
},

{
    type = "Button",
    name = "btnKivrenClearSearch",
    text = "X",
    visible = false,
    tooltip_text = "Clear map search",
    tooltip_name = "tooltip",
    position = {0.362, 0.0725,},
    size = {0.021, 0.0296,},
    Clip = true,
    buttonType = "ClickOnRelease",
    HitArea = {
        {
            type = "Rectangle",
            size = {1, 1,},
            position = {0, 0,},
        },
    },
    style = {"DefaultStyles", "defStyleButton",},
    Presentation = {
        Art = {
            {
                type = "Rectangle",
                ID = 27,
                colour = {0, 0, 0, 0,},
                states = {"Normal", "Active", "Hover", "Disabled", "Checked",},
            },
            {
                type = "Rectangle",
                ID = 28,
                colour = {0, 0, 0, 0,},
                states = {"Normal", "Active", "Hover", "Disabled", "Checked",},
            },
            {
                type = "Rectangle",
                ID = 30,
                colour = {0, 0, 0, 0,},
                states = {"Normal", "Active", "Hover", "Disabled", "Checked",},
            },
            {
                type = "Rectangle",
                ID = 31,
                colour = {0, 0, 0, 0,},
                states = {"Normal", "Active", "Hover", "Disabled", "Checked",},
            },
            {
                type = "Text",
                ID = 29,
                position = {0, 0.07,},
                fontname = "quorum medium bold13",
                textColourTop = {225, 225, 220, 255,},
                textColourBottom = {180, 184, 179, 255,},
                horzAlign = "Centre",
                states = {"Normal", "Active", "Hover", "Disabled", "Checked",},
            },
        },
    },
},

{
    type = "ArtLabel",
    name = "artKivrenPlayersArrow",
    HitArea = {},
    position = {0.4361, 0.0747,},
    size = {0.0163, 0.0248,},
    Clip = true,
    style = {"DefaultStyles", "defStyleLabel",},
    Presentation = {
        Art = {
            {
                type = "Graphic",
                ID = 997021,
                texture = "art/ui/textures/rewired/toolbar_arrow.tga",
                states = {"Normal", "Disabled", "Active", "Hover", "Checked"},
            },
        },
    },
},

{
    type = "Button",
    name = "btnKivrenRandomMap",
    text = "",
    tooltip_text = "Select a random visible map",
    tooltip_name = "tooltip",
    position = {0.458, 0.0725,},
    size = {0.020, 0.027,},
    Clip = true,
    buttonType = "ClickOnRelease",
    HitArea = {
        {
            type = "Rectangle",
            size = {1, 1,},
            position = {0, 0,},
        },
    },
    style = {"DefaultStyles", "defStyleButton",},
    Presentation = {
        Art = {
            {
                type = "Rectangle",
                ID = 997030,
                colour = {165, 175, 180, 28,},
                states = {"Hover", "Active",},
            },
            {
                type = "Graphic",
                ID = 997031,
                position = {-0.060, 0.025,},
                size = {1, 1,},
                texture = "art/ui/textures/rewired/toolbar_dice.tga",
                states = {"Normal", "Disabled", "Active"},
            },
            {
                type = "Graphic",
                ID = 997032,
                position = {-0.060, 0.025,},
                size = {1, 1,},
                texture = "art/ui/textures/rewired/toolbar_dice_hover.tga",
                states = {"Hover", "Checked"},
            },
        },
    },
},

{
    ListBox = {
        visible = false,
        ItemsGroup = {
            type = "Group",
            name = "items_lstBox_cmbKivrenMapPlayers",
            position = {0, 0,},
            Clip = true,
            HitArea = {
                {
                    type = "Rectangle",
                    size = {1, 1,},
                    position = {0, 0,},
                },
            },
            Presentation = {
                Art = {
                    {
                        ID = 996000,
                        type = "Rectangle",
                        states = {"Normal", "Active", "Hover", "Disabled",},
                    },
                    {
                        type = "Rectangle",
                        ID = 996001,
                        colour = {112, 112, 112, 255,},
                        rectangleType = "Border",
                        states = {"Normal", "Active", "Hover", "Disabled",},
                    },
                },
                Sound = {
                    {
                        sample = "cursor_over_small_button",
                        event = "OnHover",
                    },
                    {
                        sample = "small_button_menu",
                        event = "OnClick",
                    },
                },
            },
            size = {0.066, 0.130,},
        },
        maxItems = -1,
        ItemTemplate = {
            type = "TextListBoxItem",
            text = "",
            HitArea = {
                {
                    type = "Rectangle",
                    size = {1, 1,},
                    position = {0, 0,},
                },
            },
            name = "itemTmplt_lstBox_cmbKivrenMapPlayers",
            position = {0, 0,},
            Clip = true,
            Presentation = {
                Art = {
                    {
                        type = "Text",
                        textColourBottom = {255, 252, 253, 255,},
                        fontname = "quorum medium bold13",
                        textColourTop = {255, 255, 255, 255,},
                        position = {0.05353, 0,},
                        ID = 996002,
                        size = {0.89549, 1,},
                        dropShadow = true,
                        states = {"Normal", "Disabled", "Active", "Hover",},
                    },
                    {
                        type = "Rectangle",
                        position = {0.02306, 0,},
                        ID = 996003,
                        colour = {255, 0, 0, 128,},
                        size = {0.95388, 1,},
                        states = {"Hover", "Checked", "CheckedDisabled", "CheckedActive", "CheckedHover",},
                    },
                    {
                        type = "Text",
                        textColourBottom = {255, 220, 4, 255,},
                        fontname = "quorum medium bold13",
                        textColourTop = {255, 200, 6, 255,},
                        position = {0.05400, 0,},
                        ID = 996004,
                        size = {0.89500, 1,},
                        dropShadow = true,
                        states = {"Checked", "CheckedDisabled", "CheckedActive", "CheckedHover",},
                    },
                },
                Sound = {
                    {
                        sample = "cursor_over_small_button",
                        event = "OnHover",
                    },
                    {
                        sample = "small_button_menu",
                        event = "OnClick",
                    },
                },
            },
            size = {0.066, 0.020,},
        },
        HitArea = {
            {
                type = "Rectangle",
                size = {1, 1,},
                position = {0, 0,},
            },
        },
        name = "lstBox_cmbKivrenMapPlayers",
        position = {0, 0,},
        ScrollBar = {
            visible = false,
            type = "ScrollBar",
            ButtonTrack = {
                type = "Button",
                name = "btnTrk_scrlBar_lstBox_cmbKivrenMapPlayers",
                position = {0, 0.02500,},
                HitArea = {
                    {
                        type = "Rectangle",
                        size = {1, 1,},
                        position = {0, 0,},
                    },
                },
                text = "",
                Clip = true,
                size = {0.02000, 0.05654,},
            },
            range = {0, 0,},
            ButtonDecrement = {
                type = "Button",
                buttonType = "ClickOnPress",
                text = "",
                HitArea = {
                    {
                        type = "Rectangle",
                        size = {1, 1,},
                        position = {0, 0,},
                    },
                },
                name = "btnDec_scrlBar_lstBox_cmbKivrenMapPlayers",
                position = {0, 0,},
                Clip = true,
                Presentation = {
                    Art = {
                        {
                            type = "Graphic",
                            ID = 996005,
                            colour = "White",
                            texture = "art/ui/textures/btn_scrollup_square_up.tga",
                            states = {"Normal", "Active", "Disabled",},
                        },
                        {
                            type = "Graphic",
                            ID = 996006,
                            colour = "White",
                            texture = "art/ui/textures/btn_scrollup_square_hover.tga",
                            states = {"Hover",},
                        },
                    },
                },
                size = {0.02000, 0.02500,},
            },
            ButtonIncrement = {
                type = "Button",
                buttonType = "ClickOnPress",
                text = "",
                HitArea = {
                    {
                        type = "Rectangle",
                        size = {1, 1,},
                        position = {0, 0,},
                    },
                },
                name = "btnInc_scrlBar_lstBox_cmbKivrenMapPlayers",
                position = {0, 0.13000,},
                Clip = true,
                Presentation = {
                    Art = {
                        {
                            type = "Graphic",
                            ID = 996007,
                            colour = "White",
                            texture = "art/ui/textures/btn_scrolldown_square_up.tga",
                            states = {"Normal", "Active", "Disabled",},
                        },
                        {
                            type = "Graphic",
                            ID = 996008,
                            colour = "White",
                            texture = "art/ui/textures/btn_scrolldown_square_hover.tga",
                            states = {"Hover",},
                        },
                    },
                },
                size = {0.02000, 0.02500,},
            },
            HitArea = {
                {
                    type = "Rectangle",
                    size = {1, 1,},
                    position = {0, 0,},
                },
            },
            name = "scrlBar_lstBox_cmbKivrenMapPlayers",
            position = {0.07000, 0,},
            stepSize = 0,
            Clip = true,
            Presentation = {
                Art = {
                    {
                        type = "Graphic",
                        colour = {255, 255, 255, 180,},
                        ID = 996009,
                        size = {1, 2.22222,},
                        texture = "art/ui/textures/btn_scrollbar_background.tga",
                        states = {"Normal", "Active", "Hover", "Disabled",},
                    },
                },
            },
            size = {0.02000, 0.15500,},
        },
        type = "TextListBox",
        Clip = true,
        size = {0.066, 0.130,},
    },
    type = "ComboBox",
    Label = {
        type = "Button",
        tooltip_text = "Filter maps by maximum players",
        text = "",
        HitArea = {
            {
                type = "Rectangle",
                size = {1, 1,},
                position = {0, 0,},
            },
        },
        name = "lbl_cmbKivrenMapPlayers",
        position = {0, 0,},
        Clip = true,
        tooltip_name = "tooltip",
        Presentation = {
            Art = {
                {
                    type = "Rectangle",
                    ID = 997010,
                    colour = {165, 175, 180, 28,},
                    states = {"Hover", "Active",},
                },
                {
                    type = "Text",
                    ID = 997011,
                    position = {0.01856, 0.15,},
                    size = {0.72386, 0.85,},
                    horzAlign = "Centre",
                    fontname = "quorum medium bold13",
                    textColourTop = {235, 235, 230, 255,},
                    textColourBottom = {215, 215, 210, 255,},
                    states = {"Normal", "Disabled", "Active", "Hover", "Checked",},
                },
            },
        },
        size = {0.066, 0.027,},
    },
    tooltip_text = "Filter maps by maximum players",
    ArrowButton = {
        type = "Button",
        tooltip_text = "Filter maps by maximum players",
        text = "",
        HitArea = {},
        name = "btn_cmbKivrenMapPlayers",
        visible = false,
        position = {0.065, 0,},
        Clip = true,
        tooltip_name = "tooltip",
        Presentation = {},
        size = {0.001, 0.027,},
    },
    HitArea = {
        {
            type = "Rectangle",
            size = {1, 1,},
            position = {0, 0,},
        },
    },
    name = "cmbKivrenMapPlayers",
    position = {0.389, 0.0725,},
    tooltip_name = "tooltip",
    style = {"UIStyles", "_list_ArmyPainter_2",},
    Clip = true,
    size = {0.066, 0.027,},
},
