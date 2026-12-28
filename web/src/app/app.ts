import { ChangeDetectionStrategy, Component, OnInit, inject } from '@angular/core';
import { HlmTabsImports } from '@spartan-ng/helm/tabs';
import { GroundWsService } from './core/services/ground-ws.service';
import { DroneListComponent } from './features/fleet/drone-list.component';
import { DronePanelComponent } from './features/fleet/drone-panel.component';
import { RadarCanvasComponent } from './features/radar/radar-canvas.component';
import { RadarToolbarComponent } from './features/radar/radar-toolbar.component';

@Component({
  selector: 'app-root',
  standalone: true,
  imports: [
    HlmTabsImports,
    RadarToolbarComponent,
    RadarCanvasComponent,
    DronePanelComponent,
    DroneListComponent,
  ],
  changeDetection: ChangeDetectionStrategy.OnPush,
  templateUrl: './app.html',
})
export class App implements OnInit {
  private readonly ws = inject(GroundWsService);

  ngOnInit(): void {
    this.ws.connect('ws://localhost:9002');
  }
}
