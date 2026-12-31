target_sources(
    flameshot
    PRIVATE
    lancrypto.h
    lancrypto.cpp
    lanprotocol.h
    lanprotocol.cpp
    lanshareconfig.h
    lanshareconfig.cpp
    lanshareservice.h
    lanshareservice.cpp
    lansenddialog.h
    lansenddialog.cpp
    lanreceiveprompt.h
    lanreceiveprompt.cpp
)

if(WIN32)
    target_link_libraries(flameshot bcrypt)
endif()
