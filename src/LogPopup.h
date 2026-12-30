#pragma once

/* After a fight in a raid or strike, shows a popup as soon as Wingman has the log of the own kill. */
namespace LogPopup
{
    /* Call once per frame. The offset moves below the popup. */
    void Update(float &offset_y);
}
